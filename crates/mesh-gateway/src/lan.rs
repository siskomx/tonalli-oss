//! Encrypted Wi-Fi link to a CYD messenger board. The other side, and the frame format, are in
//! experiments/cyd-messenger/src/lanlink.h. The key arrives only over a paired Bluetooth or USB link.
use crate::MeshError;
use chacha20poly1305::{
    aead::{Aead, KeyInit, Payload},
    XChaCha20Poly1305, XNonce,
};
use meshtastic::api::StreamHandle;
use std::{net::SocketAddr, time::Duration};
use tokio::{
    io::{AsyncReadExt, AsyncWriteExt, DuplexStream},
    net::{TcpStream, UdpSocket},
    time::{timeout, Instant},
};

const FIND_PORT: u16 = 4406;
const LINK_PORT: u16 = 4407;
const HELLO: usize = 16;
const NONCE: usize = 24;
const TAG: usize = 16;
const MAX_PLAIN: usize = 1024;
const BEAT: Duration = Duration::from_secs(5);
const LOST: Duration = Duration::from_secs(15);

#[derive(Clone)]
pub struct LanLink {
    pub node: u32,
    pub key: [u8; 32],
}

struct Channel {
    cipher: XChaCha20Poly1305,
    bound: [u8; 1 + 2 * HELLO + 4],
    me: u8,
    sent: u32,
    received: u32,
}
impl Channel {
    fn new(key: &[u8; 32], client: &[u8; HELLO], board: &[u8; HELLO], me: u8) -> Self {
        let mut bound = [0; 1 + 2 * HELLO + 4];
        bound[1..=HELLO].copy_from_slice(client);
        bound[1 + HELLO..1 + 2 * HELLO].copy_from_slice(board);
        Self {
            cipher: XChaCha20Poly1305::new(&(*key).into()),
            bound,
            me,
            sent: 0,
            received: 0,
        }
    }
    fn aad(&mut self, from: u8, position: u32) -> &[u8] {
        self.bound[0] = from;
        self.bound[1 + 2 * HELLO..].copy_from_slice(&position.to_le_bytes());
        &self.bound
    }
    fn seal(&mut self, plain: &[u8], nonce: [u8; NONCE]) -> Result<Vec<u8>, MeshError> {
        let cipher = self.cipher.clone();
        let (me, position) = (self.me, self.sent);
        let sealed = cipher
            .encrypt(
                &XNonce::from(nonce),
                Payload {
                    msg: plain,
                    aad: self.aad(me, position),
                },
            )
            .map_err(|_| MeshError::Connection)?;
        self.sent = position.checked_add(1).ok_or(MeshError::Disconnected)?;
        let size = u16::try_from(NONCE + sealed.len()).map_err(|_| MeshError::Connection)?;
        Ok([&size.to_be_bytes()[..], &nonce, &sealed].concat())
    }
    /// Takes one frame off the front of `input`, or returns `None` when more bytes are needed.
    fn open(&mut self, input: &mut Vec<u8>) -> Result<Option<Vec<u8>>, MeshError> {
        let Some(size) = input.first_chunk::<2>() else {
            return Ok(None);
        };
        let size = usize::from(u16::from_be_bytes(*size));
        if !(NONCE + TAG..=MAX_PLAIN + NONCE + TAG).contains(&size) {
            return Err(MeshError::Disconnected);
        }
        if input.len() < 2 + size {
            return Ok(None);
        }
        let frame: Vec<u8> = input.drain(..2 + size).skip(2).collect();
        let nonce = XNonce::try_from(&frame[..NONCE]).map_err(|_| MeshError::Disconnected)?;
        let cipher = self.cipher.clone();
        let (from, position) = (3 - self.me, self.received);
        let plain = cipher
            .decrypt(
                &nonce,
                Payload {
                    msg: &frame[NONCE..],
                    aad: self.aad(from, position),
                },
            )
            .map_err(|_| MeshError::Disconnected)?;
        self.received = position.checked_add(1).ok_or(MeshError::Disconnected)?;
        Ok(Some(plain))
    }
}
fn random<const N: usize>() -> Result<[u8; N], MeshError> {
    let mut bytes = [0; N];
    getrandom::fill(&mut bytes).map_err(|_| MeshError::Connection)?;
    Ok(bytes)
}

/// Asks the local network where the board is. The answer is not trusted: only the key proves the board.
async fn find(node: u32) -> Result<SocketAddr, MeshError> {
    let unavailable = |_| MeshError::Connection;
    // Broadcast from the network that has the default route, not from a virtual adapter. Sends nothing.
    let route = UdpSocket::bind("0.0.0.0:0").await.map_err(unavailable)?;
    let local = match route.connect("192.0.2.1:9").await {
        Ok(()) => route.local_addr().map_err(unavailable)?.ip(),
        Err(_) => std::net::Ipv4Addr::UNSPECIFIED.into(),
    };
    let socket = UdpSocket::bind((local, 0)).await.map_err(unavailable)?;
    socket.set_broadcast(true).map_err(unavailable)?;
    let mut request = *b"CYD?\0\0\0\0";
    request[4..].copy_from_slice(&node.to_le_bytes());
    let mut answer = request;
    answer[3] = b'!';
    for _ in 0..5 {
        socket
            .send_to(&request, ("255.255.255.255", FIND_PORT))
            .await
            .map_err(unavailable)?;
        let until = Instant::now() + Duration::from_millis(500);
        let mut bytes = [0; 16];
        while let Ok(received) = tokio::time::timeout_at(until, socket.recv_from(&mut bytes)).await
        {
            // Windows reports an unrelated unreachable port here; keep waiting.
            if let Ok((size, from)) = received {
                if bytes[..size] == answer {
                    return Ok(SocketAddr::new(from.ip(), LINK_PORT));
                }
            }
        }
    }
    Err(MeshError::Connection)
}

pub(crate) async fn connect(link: &LanLink) -> Result<StreamHandle<DuplexStream>, MeshError> {
    connect_to(find(link.node).await?, &link.key).await
}
async fn connect_to(
    address: SocketAddr,
    key: &[u8; 32],
) -> Result<StreamHandle<DuplexStream>, MeshError> {
    let start = async {
        let mut tcp = TcpStream::connect(address).await?;
        tcp.set_nodelay(true)?;
        let client: [u8; HELLO] = random().map_err(std::io::Error::other)?;
        tcp.write_all(&client).await?;
        let mut board = [0; HELLO];
        tcp.read_exact(&mut board).await?;
        Ok::<_, std::io::Error>((tcp, Channel::new(key, &client, &board, 1)))
    };
    let (mut tcp, mut channel) = timeout(Duration::from_secs(4), start)
        .await
        .map_err(|_| MeshError::Connection)?
        .map_err(|_| MeshError::Connection)?;
    let mut input = Vec::new();
    let mut chunk = [0; 1024];
    let proof = async {
        loop {
            if let Some(plain) = channel.open(&mut input)? {
                return Ok(plain);
            }
            match tcp.read(&mut chunk).await {
                Ok(size) if size > 0 => input.extend_from_slice(&chunk[..size]),
                _ => return Err(MeshError::Connection),
            }
        }
    };
    let first = timeout(Duration::from_secs(4), proof)
        .await
        .map_err(|_| MeshError::Connection)??;

    let (radio, mut app) = tokio::io::duplex(4096);
    let task = tokio::spawn(async move {
        // Any error ends the task and closes `app`, which the session sees as a lost radio.
        let work = async {
            app.write_all(&first).await.map_err(|_| ())?;
            let (mut reader, mut writer) = tcp.split();
            let mut outgoing = [0; MAX_PLAIN];
            let mut heard = Instant::now();
            let mut beat = tokio::time::interval(BEAT);
            loop {
                let mut plain: Option<&[u8]> = None;
                tokio::select! {
                    size = reader.read(&mut chunk) => {
                        let size = size.ok().filter(|n| *n > 0).ok_or(())?;
                        input.extend_from_slice(&chunk[..size]);
                        while let Some(plain) = channel.open(&mut input).map_err(|_| ())? {
                            heard = Instant::now();
                            app.write_all(&plain).await.map_err(|_| ())?;
                        }
                    }
                    size = app.read(&mut outgoing) => {
                        let size = size.ok().filter(|n| *n > 0).ok_or(())?;
                        plain = Some(&outgoing[..size]);
                    }
                    _ = beat.tick() => {
                        if heard.elapsed() > LOST {
                            return Err(());
                        }
                        plain = Some(&[]);
                    }
                }
                if let Some(plain) = plain {
                    let frame = random()
                        .and_then(|nonce| channel.seal(plain, nonce))
                        .map_err(|_| ())?;
                    timeout(LOST, writer.write_all(&frame))
                        .await
                        .map_err(|_| ())?
                        .map_err(|_| ())?;
                }
            }
        };
        let _: Result<(), ()> = work.await;
        Ok(())
    });
    Ok(StreamHandle {
        stream: radio,
        join_handle: Some(tokio_util::task::AbortOnDropHandle::new(task)),
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn pair() -> (Channel, Channel) {
        let key = std::array::from_fn(|i| i as u8);
        let client = std::array::from_fn(|i| 0x10 + i as u8);
        let board = std::array::from_fn(|i| 0x20 + i as u8);
        (
            Channel::new(&key, &client, &board, 1),
            Channel::new(&key, &client, &board, 2),
        )
    }

    #[test]
    fn frames_match_the_board_and_reject_repeats_and_changes() {
        let (mut phone, mut board) = pair();
        let nonce = std::array::from_fn(|i| 0x40 + i as u8);
        let frame = phone.seal(b"hola", nonce).unwrap();
        let hex: String = frame.iter().map(|b| format!("{b:02x}")).collect();
        // The same bytes are checked in experiments/cyd-messenger/test/test_protocol.cpp.
        assert_eq!(hex, "002c404142434445464748494a4b4c4d4e4f5051525354555657bc566911b3e32745cdc4322a27c08c9a0541a924");
        let mut input = frame[..9].to_vec();
        assert_eq!(board.open(&mut input), Ok(None));
        input = frame.clone();
        assert_eq!(board.open(&mut input), Ok(Some(b"hola".to_vec())));
        assert!(board.open(&mut frame.clone()).is_err(), "repeated");
        assert!(phone.open(&mut frame.clone()).is_err(), "sent back");
        let mut changed = frame;
        changed[30] ^= 1;
        assert!(pair().1.open(&mut changed).is_err());
        assert!(pair().1.open(&mut vec![0xff, 0xff]).is_err());
    }

    async fn board(listener: tokio::net::TcpListener, key: [u8; 32]) -> Vec<u8> {
        let (mut tcp, _) = listener.accept().await.unwrap();
        let mut client = [0; HELLO];
        tcp.read_exact(&mut client).await.unwrap();
        tcp.write_all(&[7; HELLO]).await.unwrap();
        let mut channel = Channel::new(&key, &client, &[7; HELLO], 2);
        tcp.write_all(&channel.seal(b"", random().unwrap()).unwrap())
            .await
            .unwrap();
        let (mut input, mut chunk) = (Vec::new(), [0; 256]);
        loop {
            while let Ok(Some(plain)) = channel.open(&mut input) {
                if !plain.is_empty() {
                    let echo = channel.seal(&plain, random().unwrap()).unwrap();
                    tcp.write_all(&echo).await.unwrap();
                    // Closing with unread bytes would reset the connection and lose the echo.
                    tcp.shutdown().await.unwrap();
                    while tcp.read(&mut chunk).await.is_ok_and(|size| size > 0) {}
                    return plain;
                }
            }
            match tcp.read(&mut chunk).await {
                Ok(size) if size > 0 => input.extend_from_slice(&chunk[..size]),
                _ => return Vec::new(),
            }
        }
    }

    #[tokio::test]
    async fn a_board_with_the_key_connects_and_a_lost_one_closes_the_stream() {
        let listener = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
        let address = listener.local_addr().unwrap();
        let server = tokio::spawn(board(listener, [3; 32]));
        let mut link = connect_to(address, &[3; 32]).await.ok().unwrap();
        link.stream.write_all(b"hola").await.unwrap();
        let mut received = Vec::new();
        link.stream.read_to_end(&mut received).await.unwrap();
        assert_eq!(received, b"hola");
        assert_eq!(server.await.unwrap(), b"hola");
    }

    #[tokio::test]
    async fn a_board_without_the_key_is_refused() {
        let listener = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
        let address = listener.local_addr().unwrap();
        let server = tokio::spawn(board(listener, [4; 32]));
        assert!(connect_to(address, &[3; 32]).await.is_err());
        assert!(server.await.unwrap().is_empty());
    }
}
