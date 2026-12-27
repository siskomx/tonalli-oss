pub use crate::lan::LanLink;
use crate::{config::Config, lan, MeshError};
use fs2::FileExt;
use meshtastic::{
    api::{ConnectedStreamApi, StreamApi},
    packet::{PacketDestination, PacketReceiver, PacketRouter},
    protobufs::{self, from_radio::PayloadVariant},
    types::{MeshChannel, NodeId},
};
use sha2::{Digest, Sha256};
use std::{
    collections::{BTreeMap, BTreeSet},
    fs::{File, OpenOptions},
    future::Future,
    path::Path,
    time::Duration,
};
use tokio_util::sync::CancellationToken;

pub trait RadioTransport {
    fn receive(&mut self) -> impl Future<Output = Result<protobufs::FromRadio, MeshError>> + Send;
    /// Returns the packet's number.
    fn send_text(
        &mut self,
        node: u32,
        channel: u32,
        text: &str,
    ) -> impl Future<Output = Result<u32, MeshError>> + Send;
    /// To the radio itself, on the application port its firmware ignores unless it is a CYD board.
    fn send_private(
        &mut self,
        node: u32,
        payload: Vec<u8>,
    ) -> impl Future<Output = Result<(), MeshError>> + Send;
    fn close(&mut self) -> impl Future<Output = Result<(), MeshError>> + Send;
}

pub struct LiveTransport {
    api: Option<ConnectedStreamApi>,
    receiver: PacketReceiver,
    lease: Option<File>,
    #[cfg(feature = "ble")]
    ble_selector: Option<String>,
}
/// The SDK numbers each packet itself and shows the number only in this local copy.
struct LocalEcho(NodeId, u32);
impl PacketRouter<(), std::convert::Infallible> for LocalEcho {
    fn handle_packet_from_radio(
        &mut self,
        _packet: protobufs::FromRadio,
    ) -> Result<(), std::convert::Infallible> {
        Ok(())
    }
    fn handle_mesh_packet(
        &mut self,
        packet: protobufs::MeshPacket,
    ) -> Result<(), std::convert::Infallible> {
        self.1 = packet.id;
        Ok(())
    }
    fn source_node_id(&self) -> NodeId {
        self.0
    }
}
impl RadioTransport for LiveTransport {
    async fn receive(&mut self) -> Result<protobufs::FromRadio, MeshError> {
        self.receiver.recv().await.ok_or(MeshError::Disconnected)
    }
    async fn send_text(&mut self, node: u32, channel: u32, text: &str) -> Result<u32, MeshError> {
        let api = self.api.as_mut().ok_or(MeshError::Disconnected)?;
        let channel = MeshChannel::from(channel);
        let mut echo = LocalEcho(node.into(), 0);
        api.send_text(
            &mut echo,
            text.into(),
            PacketDestination::Broadcast,
            false,
            channel,
        )
        .await
        .map_err(|_| MeshError::Connection)?;
        Ok(echo.1)
    }
    async fn send_private(&mut self, node: u32, payload: Vec<u8>) -> Result<(), MeshError> {
        let api = self.api.as_mut().ok_or(MeshError::Disconnected)?;
        api.send_mesh_packet(
            &mut LocalEcho(node.into(), 0),
            payload.into(),
            protobufs::PortNum::PrivateApp,
            PacketDestination::Local,
            MeshChannel::from(0),
            false,
            false,
            false,
            None,
            None,
        )
        .await
        .map_err(|_| MeshError::Connection)
    }
    async fn close(&mut self) -> Result<(), MeshError> {
        let mut result = Ok(());
        if let Some(api) = self.api.take() {
            result = tokio::time::timeout(Duration::from_secs(3), api.disconnect())
                .await
                .map_err(|_| MeshError::Shutdown)
                .and_then(|value| value.map(|_| ()).map_err(|_| MeshError::Shutdown));
        }
        #[cfg(feature = "ble")]
        if let Some(selector) = self.ble_selector.take() {
            let released = tokio::time::timeout(Duration::from_secs(5), release_ble(&selector))
                .await
                .map_err(|_| MeshError::Shutdown)
                .and_then(|r| r);
            if released.is_err() {
                result = released;
            }
        }
        // Released here, not on drop, so the same radio can be opened again at once.
        self.lease = None;
        result
    }
}
#[cfg(feature = "ble")]
async fn release_ble(selector: &str) -> Result<(), MeshError> {
    use btleplug::api::{Central, Manager as _, Peripheral as _};
    let manager = btleplug::platform::Manager::new()
        .await
        .map_err(|_| MeshError::Shutdown)?;
    for adapter in manager.adapters().await.map_err(|_| MeshError::Shutdown)? {
        let _ = adapter.stop_scan().await;
        for peripheral in adapter
            .peripherals()
            .await
            .map_err(|_| MeshError::Shutdown)?
        {
            if peripheral
                .address()
                .to_string()
                .eq_ignore_ascii_case(selector)
                && peripheral
                    .is_connected()
                    .await
                    .map_err(|_| MeshError::Shutdown)?
            {
                peripheral
                    .disconnect()
                    .await
                    .map_err(|_| MeshError::Shutdown)?;
            }
        }
    }
    Ok(())
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ConnectionState {
    Ready,
    Stopped,
}

#[derive(Clone, serde::Serialize, serde::Deserialize)]
#[serde(deny_unknown_fields)]
pub struct ChannelInfo {
    pub index: u32,
    pub name: String,
    pub uplink_enabled: bool,
    pub downlink_enabled: bool,
}
pub struct RadioText {
    pub from: u32,
    pub channel: u32,
    pub id: u32,
    pub text: String,
}
#[derive(Clone, PartialEq, serde::Serialize)]
pub struct NodeInfo {
    pub id: String,
    pub long_name: String,
    pub short_name: String,
}
/// Asked by the person at a connected CYD board: `A` for the AI, `B` for the books.
pub struct Question {
    pub kind: char,
    pub text: String,
}
pub enum RadioEvent {
    Text(RadioText),
    Question(Question),
    /// A CYD board shows our packet, and this many more boards confirmed it.
    Received {
        packet: u32,
        boards: u8,
    },
    NodesChanged,
}
/// Returns whether the directory changed. Other people's nodes arrive over the air, so an unusable
/// one, or one past the limit, is left out of the list instead of ending the radio session.
fn update_node(
    nodes: &mut BTreeMap<u32, NodeInfo>,
    info: protobufs::NodeInfo,
    limit: usize,
) -> bool {
    if info.num == 0 || (!nodes.contains_key(&info.num) && nodes.len() >= limit) {
        return false;
    }
    let label = |value: &str, maximum| {
        value
            .chars()
            .filter(|c| !c.is_control())
            .take(maximum)
            .collect()
    };
    let node = NodeInfo {
        id: format!("!{:08x}", info.num),
        long_name: label(info.user.as_ref().map_or("", |u| &u.long_name), 64),
        short_name: label(info.user.as_ref().map_or("", |u| &u.short_name), 16),
    };
    if nodes.get(&info.num) == Some(&node) {
        return false;
    }
    nodes.insert(info.num, node);
    true
}
#[derive(serde::Serialize)]
pub struct Device {
    pub selector: String,
    pub name: String,
}
pub async fn devices(transport: &str) -> Result<Vec<Device>, MeshError> {
    match transport {
        "serial" => Ok(meshtastic::utils::stream::available_serial_ports()
            .map_err(|_| MeshError::Connection)?
            .into_iter()
            .take(32)
            .map(|selector| Device {
                name: selector.clone(),
                selector,
            })
            .collect()),
        #[cfg(feature = "ble")]
        "ble" => Ok(
            meshtastic::utils::stream::available_ble_devices(Duration::from_secs(3))
                .await
                .map_err(|_| MeshError::Connection)?
                .into_iter()
                .take(32)
                .map(|device| Device {
                    selector: device.mac_address.to_string(),
                    name: device
                        .name
                        .unwrap_or_else(|| "Meshtastic".into())
                        .chars()
                        .filter(|c| !c.is_control())
                        .take(64)
                        .collect(),
                })
                .collect(),
        ),
        _ => Err(MeshError::UnsupportedTransport),
    }
}

/// Set in the node number of a CYD board's link; the person at the board has the same number without it.
const LINK_NODE: u32 = 0x8000_0000;

pub struct Gateway<T: RadioTransport> {
    transport: T,
    pub firmware: String,
    pub channels: BTreeSet<u32>,
    pub channel_info: Vec<ChannelInfo>,
    nodes: BTreeMap<u32, NodeInfo>,
    node_limit: usize,
    own_node: u32,
    wifi_key: Option<[u8; 32]>,
    state: ConnectionState,
    stop: CancellationToken,
}

fn lease(config: &Config) -> Result<File, MeshError> {
    let directory = &config.radio.lock_directory;
    if !directory.is_absolute() {
        return Err(MeshError::Configuration);
    }
    std::fs::create_dir_all(directory).map_err(|_| MeshError::Configuration)?;
    let directory = directory
        .canonicalize()
        .map_err(|_| MeshError::Configuration)?;
    if directory.ancestors().any(|p| p.join(".git").exists()) {
        return Err(MeshError::Configuration);
    }
    let selector = if config.radio.transport == "ble" {
        config.radio.selector.replace(':', "").to_ascii_lowercase()
    } else {
        config.radio.selector.clone()
    };
    let identity = format!("{}:{selector}", config.radio.transport);
    let path = directory.join(format!("{:x}.lock", Sha256::digest(identity.as_bytes())));
    if path
        .symlink_metadata()
        .is_ok_and(|m| m.file_type().is_symlink() || !m.is_file())
    {
        return Err(MeshError::Configuration);
    }
    let file = OpenOptions::new()
        .read(true)
        .write(true)
        .create(true)
        .truncate(false)
        .open(&path)
        .map_err(|_| MeshError::Configuration)?;
    file.try_lock_exclusive().map_err(|_| MeshError::Busy)?;
    Ok(file)
}

pub async fn open(
    config: &Config,
    handoff_confirmed: bool,
    stop: CancellationToken,
) -> Result<Gateway<LiveTransport>, MeshError> {
    if !config.enabled {
        return Err(MeshError::Configuration);
    }
    if !handoff_confirmed {
        return Err(MeshError::HandoffRequired);
    }
    if stop.is_cancelled() {
        return Err(MeshError::Cancelled);
    }
    let owner = lease(config)?;
    let nonce = meshtastic::utils::generate_rand_id::<u32>();
    let connection = async {
        let (receiver, api) = match config.radio.transport.as_str() {
            "serial" => {
                let stream = meshtastic::utils::stream::build_serial_stream(
                    config.radio.selector.clone(),
                    Some(config.radio.baud),
                    Some(config.radio.dtr),
                    Some(config.radio.rts),
                )
                .map_err(|_| MeshError::Connection)?;
                #[cfg(unix)]
                let stream = {
                    let mut stream = stream;
                    stream
                        .stream
                        .set_exclusive(true)
                        .map_err(|_| MeshError::Busy)?;
                    stream
                };
                let (receiver, api) = StreamApi::new().connect(stream).await;
                (
                    receiver,
                    api.configure(nonce)
                        .await
                        .map_err(|_| MeshError::Connection)?,
                )
            }
            "ble" => {
                #[cfg(feature = "ble")]
                {
                    let selected =
                        meshtastic::utils::stream::BleId::from_mac_address(&config.radio.selector)
                            .map_err(|_| MeshError::Configuration)?;
                    let stream = meshtastic::utils::stream::build_ble_stream(
                        &selected,
                        // The SDK waits the entire scan duration before connecting.
                        Duration::from_millis(
                            (config.radio.connect_timeout_seconds * 1000 / 3).min(5000),
                        ),
                    )
                    .await
                    .map_err(|_| MeshError::Connection)?;
                    let (receiver, api) = StreamApi::new().connect(stream).await;
                    (
                        receiver,
                        api.configure(nonce)
                            .await
                            .map_err(|_| MeshError::Connection)?,
                    )
                }
                #[cfg(not(feature = "ble"))]
                {
                    return Err(MeshError::UnsupportedTransport);
                }
            }
            _ => return Err(MeshError::UnsupportedTransport),
        };
        Ok::<_, MeshError>((receiver, api))
    };
    let connected = tokio::select! {
        biased;
        _=stop.cancelled()=>Err(MeshError::Cancelled),
        value=tokio::time::timeout(Duration::from_secs(config.radio.connect_timeout_seconds),connection)=>value.map_err(|_|MeshError::Connection).and_then(|r|r),
    };
    let (receiver, api) = match connected {
        Ok(value) => value,
        Err(error) => {
            #[cfg(feature = "ble")]
            if config.radio.transport == "ble" {
                let _ = tokio::time::timeout(
                    Duration::from_secs(5),
                    release_ble(&config.radio.selector),
                )
                .await;
            }
            return Err(error);
        }
    };
    let transport = LiveTransport {
        api: Some(api),
        receiver,
        lease: Some(owner),
        #[cfg(feature = "ble")]
        ble_selector: (config.radio.transport == "ble").then(|| config.radio.selector.clone()),
    };
    Gateway::configure(transport, nonce, config, stop).await
}

/// Opens the same radio over the local network, with the key it gave over Bluetooth or USB.
pub async fn open_lan(
    link: &LanLink,
    config: &Config,
    stop: CancellationToken,
) -> Result<Gateway<LiveTransport>, MeshError> {
    let owner = lease(config)?;
    let nonce = meshtastic::utils::generate_rand_id::<u32>();
    let connection = async {
        let (receiver, api) = StreamApi::new().connect(lan::connect(link).await?).await;
        let api = api
            .configure(nonce)
            .await
            .map_err(|_| MeshError::Connection)?;
        Ok::<_, MeshError>((receiver, api))
    };
    let (receiver, api) = tokio::select! {
        biased;
        _=stop.cancelled()=>return Err(MeshError::Cancelled),
        value=connection=>value?,
    };
    let transport = LiveTransport {
        api: Some(api),
        receiver,
        lease: Some(owner),
        #[cfg(feature = "ble")]
        ble_selector: None,
    };
    Gateway::configure(transport, nonce, config, stop).await
}

impl<T: RadioTransport + Send> Gateway<T> {
    async fn configure(
        mut transport: T,
        nonce: u32,
        config: &Config,
        stop: CancellationToken,
    ) -> Result<Self, MeshError> {
        let mut firmware = None;
        let mut own_node = None;
        let mut nodes = BTreeMap::new();
        let mut channels = BTreeSet::new();
        let mut channel_info = Vec::new();
        let mut wifi_key = None;
        let mut complete = false;
        let read = async {
            for _ in 0..config.radio.max_config_events {
                match transport.receive().await?.payload_variant {
                    Some(PayloadVariant::MyInfo(info)) => {
                        own_node = Some(info.my_node_num);
                    }
                    Some(PayloadVariant::Metadata(info)) => {
                        if info.firmware_version.is_empty()
                            || info.firmware_version.len() > 128
                            || !info.firmware_version.is_ascii()
                            || info.firmware_version.chars().any(char::is_control)
                        {
                            return Err(MeshError::Capabilities);
                        }
                        firmware = Some(info.firmware_version);
                    }
                    Some(PayloadVariant::NodeInfo(info)) => {
                        update_node(&mut nodes, info, config.radio.max_nodes);
                    }
                    Some(PayloadVariant::Channel(mut channel)) => {
                        if let Some(settings) = channel.settings.as_mut() {
                            // Only a CYD board's key is kept: it opens the Wi-Fi link, not a channel.
                            if firmware
                                .as_ref()
                                .is_some_and(|f: &String| f.ends_with("-cyd"))
                            {
                                wifi_key = settings.psk.as_slice().try_into().ok();
                            }
                            settings.psk.fill(0);
                        }
                        if matches!(
                            protobufs::channel::Role::try_from(channel.role),
                            Ok(protobufs::channel::Role::Primary
                                | protobufs::channel::Role::Secondary)
                        ) {
                            let index = u32::try_from(channel.index)
                                .map_err(|_| MeshError::Capabilities)?;
                            if index > 7 || !channels.insert(index) {
                                return Err(MeshError::Capabilities);
                            }
                            let settings =
                                channel.settings.as_ref().ok_or(MeshError::Capabilities)?;
                            let name: String = settings
                                .name
                                .chars()
                                .filter(|c| !c.is_control())
                                .take(64)
                                .collect();
                            channel_info.push(ChannelInfo {
                                index,
                                name: if name.is_empty() {
                                    format!("Channel {}", index + 1)
                                } else {
                                    name
                                },
                                uplink_enabled: settings.uplink_enabled,
                                downlink_enabled: settings.downlink_enabled,
                            });
                        }
                    }
                    Some(PayloadVariant::ConfigCompleteId(id)) => {
                        complete |= id == nonce;
                    }
                    _ => {}
                }
                if complete && firmware.is_some() && own_node.is_some() {
                    return Ok(());
                }
            }
            Err(MeshError::Capabilities)
        };
        let result = tokio::select! {
            biased;
            _=stop.cancelled()=>Err(MeshError::Cancelled),
            value=tokio::time::timeout(Duration::from_secs(config.radio.config_timeout_seconds),read)=>value.map_err(|_|MeshError::ConfigurationTimeout).and_then(|r|r),
        };
        if let Err(error) = result {
            let _ = transport.close().await;
            return Err(error);
        }
        Ok(Self {
            transport,
            firmware: firmware.ok_or(MeshError::Capabilities)?,
            channels,
            channel_info,
            nodes,
            node_limit: config.radio.max_nodes,
            own_node: own_node.ok_or(MeshError::Capabilities)?,
            wifi_key,
            state: ConnectionState::Ready,
            stop,
        })
    }
    pub fn state(&self) -> ConnectionState {
        if self.stop.is_cancelled() {
            ConnectionState::Stopped
        } else {
            self.state
        }
    }
    pub fn lan_link(&self) -> Option<LanLink> {
        self.wifi_key.map(|key| LanLink {
            node: self.own_node,
            key,
        })
    }
    pub async fn list_nodes(&self) -> Vec<u32> {
        self.nodes.keys().copied().collect()
    }
    pub fn node_directory(&self) -> Vec<NodeInfo> {
        self.nodes.values().cloned().collect()
    }
    pub async fn send_text(&mut self, config: &Config, text: &str) -> Result<u32, MeshError> {
        let channel = config
            .radio
            .channel_index
            .ok_or(MeshError::SendNotAuthorized)?;
        if self.state != ConnectionState::Ready
            || !config.radio.accepted_firmware.contains(&self.firmware)
            || !self.channels.contains(&channel)
            || text.is_empty()
            || text.len() > 200
            || text.contains('\0')
        {
            return Err(MeshError::SendNotAuthorized);
        }
        tokio::select! {biased;_=self.stop.cancelled()=>Err(MeshError::Cancelled),r=self.transport.send_text(self.own_node,channel,text)=>r}
    }
    pub async fn receive_text(&mut self, config: &Config) -> Result<String, MeshError> {
        if self.state != ConnectionState::Ready {
            return Err(MeshError::Disconnected);
        }
        let channel = config
            .radio
            .channel_index
            .ok_or(MeshError::SendNotAuthorized)?;
        let receive = async {
            loop {
                if let Some(PayloadVariant::Packet(packet)) =
                    self.transport.receive().await?.payload_variant
                {
                    if packet.from == self.own_node || packet.channel != channel {
                        continue;
                    }
                    if let Some(protobufs::mesh_packet::PayloadVariant::Decoded(data)) =
                        packet.payload_variant
                    {
                        if data.portnum == protobufs::PortNum::TextMessageApp as i32
                            && data.payload.len() <= 200
                        {
                            if let Ok(text) = String::from_utf8(data.payload) {
                                return Ok(text);
                            }
                        }
                    }
                }
            }
        };
        tokio::select! {biased;_=self.stop.cancelled()=>Err(MeshError::Cancelled),r=tokio::time::timeout(Duration::from_secs(config.radio.receive_timeout_seconds),receive)=>r.map_err(|_|MeshError::ReceiveTimeout)?}
    }
    pub async fn receive_event(&mut self) -> Result<RadioEvent, MeshError> {
        loop {
            let frame = tokio::select! {biased;_=self.stop.cancelled()=>return Err(MeshError::Cancelled),v=self.transport.receive()=>v?};
            let packet = match frame.payload_variant {
                Some(PayloadVariant::Packet(packet)) => packet,
                Some(PayloadVariant::NodeInfo(info)) => {
                    if update_node(&mut self.nodes, info, self.node_limit) {
                        return Ok(RadioEvent::NodesChanged);
                    }
                    continue;
                }
                Some(PayloadVariant::Channel(mut channel)) => {
                    if let Some(settings) = channel.settings.as_mut() {
                        settings.psk.fill(0);
                    }
                    return Err(MeshError::Capabilities);
                }
                Some(
                    PayloadVariant::Config(_)
                    | PayloadVariant::ModuleConfig(_)
                    | PayloadVariant::Metadata(_)
                    | PayloadVariant::ConfigCompleteId(_),
                ) => return Err(MeshError::Capabilities),
                _ => continue,
            };
            if packet.from == self.own_node || !self.channels.contains(&packet.channel) {
                continue;
            }
            if let Some(protobufs::mesh_packet::PayloadVariant::Decoded(data)) =
                packet.payload_variant
            {
                // Only the board's own person, never someone heard over the air.
                if data.portnum == protobufs::PortNum::PrivateApp as i32
                    && self.wifi_key.is_some()
                    && packet.from | LINK_NODE == self.own_node
                    && data.payload.len() <= 200
                {
                    if let [b'R', a, b, c, d, boards] = data.payload[..] {
                        return Ok(RadioEvent::Received {
                            packet: u32::from_le_bytes([a, b, c, d]),
                            boards,
                        });
                    }
                    if let Some((kind @ (b'A' | b'B'), text)) = data.payload.split_first() {
                        if let Ok(text) = std::str::from_utf8(text) {
                            return Ok(RadioEvent::Question(Question {
                                kind: char::from(*kind),
                                text: text.trim().to_owned(),
                            }));
                        }
                    }
                    continue;
                }
                if data.portnum == protobufs::PortNum::TextMessageApp as i32
                    && data.payload.len() <= 200
                {
                    // Any participant can send these bytes; skip text that is not UTF-8.
                    let Ok(text) = String::from_utf8(data.payload) else {
                        continue;
                    };
                    return Ok(RadioEvent::Text(RadioText {
                        from: packet.from,
                        channel: packet.channel,
                        id: packet.id,
                        text,
                    }));
                }
            }
        }
    }
    /// Tells a CYD board that a message written on it was saved here. Other radios have no such receipt.
    pub async fn confirm(&mut self, from: u32, packet: u32) -> Result<(), MeshError> {
        if self.wifi_key.is_none() || from | LINK_NODE != self.own_node || packet == 0 {
            return Ok(());
        }
        let mut payload = vec![b'R'];
        payload.extend_from_slice(&packet.to_le_bytes());
        tokio::select! {biased;_=self.stop.cancelled()=>Err(MeshError::Cancelled),r=self.transport.send_private(self.own_node,payload)=>r}
    }
    /// Answers a question in parts of at most 200 bytes; the board joins them. An error is a short reason code.
    pub async fn answer(
        &mut self,
        kind: char,
        answer: Result<&str, &str>,
    ) -> Result<(), MeshError> {
        let (text, end) = match answer {
            Ok(text) => (text, b'.'),
            Err(reason) => (reason, b'!'),
        };
        let mut parts = text.as_bytes().chunks(200).peekable();
        loop {
            let part = parts.next().unwrap_or_default();
            let last = parts.peek().is_none();
            let mut payload = vec![kind as u8, if last { end } else { b'+' }];
            payload.extend_from_slice(part);
            tokio::select! {biased;_=self.stop.cancelled()=>return Err(MeshError::Cancelled),r=self.transport.send_private(self.own_node,payload)=>r?}
            if last {
                return Ok(());
            }
            // The board keeps few unread parts.
            tokio::time::sleep(Duration::from_millis(120)).await;
        }
    }
    pub async fn close(&mut self) -> Result<(), MeshError> {
        self.state = ConnectionState::Stopped;
        self.stop.cancel();
        self.transport.close().await
    }
}

/// Config and lock files must live outside source checkouts.
pub fn external_config(path: &Path) -> Result<(), MeshError> {
    let path = path.canonicalize().map_err(|_| MeshError::Configuration)?;
    if path.ancestors().any(|p| p.join(".git").exists()) {
        return Err(MeshError::Configuration);
    }
    Ok(())
}

#[cfg(test)]
mod node_tests {
    use super::*;

    #[test]
    fn directory_projects_only_bounded_labels_and_supports_updates_at_capacity() {
        let mut nodes = BTreeMap::new();
        let mut info = protobufs::NodeInfo {
            num: 1,
            user: Some(protobufs::User {
                long_name: "node-1\n".into(),
                short_name: "n1\0".into(),
                public_key: vec![7; 32],
                ..Default::default()
            }),
            position: Some(protobufs::Position::default()),
            ..Default::default()
        };
        assert!(update_node(&mut nodes, info.clone(), 1));
        let encoded = toml::to_string(&nodes[&1]).expect("sanitized node serialization");
        assert_eq!(nodes[&1].id, "!00000001");
        assert_eq!(nodes[&1].long_name, "node-1");
        assert_eq!(nodes[&1].short_name, "n1");
        assert!(!encoded.contains("public_key"));
        assert!(!encoded.contains("position"));
        assert!(!update_node(&mut nodes, info.clone(), 1));
        info.user.as_mut().expect("fixture user").long_name = "é".repeat(90);
        assert!(update_node(&mut nodes, info.clone(), 1));
        assert_eq!(nodes[&1].long_name.chars().count(), 64);
        info.num = 2;
        assert!(!update_node(&mut nodes, info.clone(), 1));
        assert_eq!(nodes.len(), 1);
        info.num = 0;
        assert!(!update_node(&mut nodes, info, 2));
        assert_eq!(nodes.len(), 1);
    }

    struct Scripted(
        std::collections::VecDeque<protobufs::FromRadio>,
        Vec<Vec<u8>>,
    );
    impl RadioTransport for Scripted {
        async fn receive(&mut self) -> Result<protobufs::FromRadio, MeshError> {
            self.0.pop_front().ok_or(MeshError::Disconnected)
        }
        async fn send_text(&mut self, _: u32, _: u32, _: &str) -> Result<u32, MeshError> {
            Ok(1)
        }
        async fn send_private(&mut self, _: u32, payload: Vec<u8>) -> Result<(), MeshError> {
            self.1.push(payload);
            Ok(())
        }
        async fn close(&mut self) -> Result<(), MeshError> {
            Ok(())
        }
    }

    #[tokio::test]
    async fn only_the_person_at_a_cyd_board_can_ask_and_long_answers_are_split() {
        let question = |from, payload: &[u8]| protobufs::FromRadio {
            payload_variant: Some(PayloadVariant::Packet(protobufs::MeshPacket {
                from,
                payload_variant: Some(protobufs::mesh_packet::PayloadVariant::Decoded(
                    protobufs::Data {
                        portnum: protobufs::PortNum::PrivateApp as i32,
                        payload: payload.to_vec(),
                        ..Default::default()
                    },
                )),
                ..Default::default()
            })),
            ..Default::default()
        };
        let frames = || {
            [
                question(6, b"Aother"),
                question(5, b"Zbad"),
                question(5, b"Bknots"),
            ]
        };
        let gateway = |wifi_key| Gateway {
            transport: Scripted(frames().into(), Vec::new()),
            firmware: "1-cyd".into(),
            channels: BTreeSet::from([0]),
            channel_info: Vec::new(),
            nodes: BTreeMap::new(),
            node_limit: 1,
            own_node: LINK_NODE | 5,
            wifi_key,
            state: ConnectionState::Ready,
            stop: CancellationToken::new(),
        };
        assert!(gateway(None).receive_event().await.is_err(), "other radios");
        let mut board = gateway(Some([1; 32]));
        match board.receive_event().await {
            Ok(RadioEvent::Question(q)) => assert_eq!((q.kind, q.text.as_str()), ('B', "knots")),
            _ => panic!("the question was not recognized"),
        }
        board.answer('B', Ok(&"x".repeat(250))).await.unwrap();
        board.answer('A', Err("off")).await.unwrap();
        let sent = &board.transport.1;
        assert_eq!((&sent[0][..2], sent[0].len()), (&b"B+"[..], 202));
        assert_eq!((&sent[1][..2], sent[1].len()), (&b"B."[..], 52));
        assert_eq!(sent[2], b"A!off");

        // Receipts: only from the person at the board, and only to them.
        let receipt = [b'R', 4, 3, 2, 1, 2];
        board.transport.0 = [question(6, &receipt), question(5, &receipt)].into();
        assert!(matches!(
            board.receive_event().await,
            Ok(RadioEvent::Received {
                packet: 0x0102_0304,
                boards: 2
            })
        ));
        assert!(board.transport.0.is_empty());
        board.confirm(5, 0x0102_0304).await.unwrap();
        board.confirm(6, 9).await.unwrap();
        assert_eq!(board.transport.1[3..], [vec![b'R', 4, 3, 2, 1]]);
        let mut other = gateway(None);
        other.confirm(5, 9).await.unwrap();
        assert!(other.transport.1.is_empty());
    }

    #[tokio::test]
    async fn malformed_text_and_extra_nodes_from_others_do_not_end_the_session() {
        let frame = |payload_variant| protobufs::FromRadio {
            payload_variant: Some(payload_variant),
            ..Default::default()
        };
        let text = |payload: &[u8]| {
            frame(PayloadVariant::Packet(protobufs::MeshPacket {
                from: 2,
                id: 9,
                payload_variant: Some(protobufs::mesh_packet::PayloadVariant::Decoded(
                    protobufs::Data {
                        portnum: protobufs::PortNum::TextMessageApp as i32,
                        payload: payload.to_vec(),
                        ..Default::default()
                    },
                )),
                ..Default::default()
            }))
        };
        let node = |num| {
            frame(PayloadVariant::NodeInfo(protobufs::NodeInfo {
                num,
                ..Default::default()
            }))
        };
        let mut gateway = Gateway {
            transport: Scripted(
                [node(0), node(7), text(&[0xff, 0xfe]), text(b"hola")].into(),
                Vec::new(),
            ),
            firmware: "test".into(),
            channels: BTreeSet::from([0]),
            channel_info: Vec::new(),
            nodes: BTreeMap::from([(
                1,
                NodeInfo {
                    id: "!00000001".into(),
                    long_name: String::new(),
                    short_name: String::new(),
                },
            )]),
            node_limit: 1,
            own_node: 1,
            wifi_key: None,
            state: ConnectionState::Ready,
            stop: CancellationToken::new(),
        };
        match gateway.receive_event().await {
            Ok(RadioEvent::Text(message)) => assert_eq!(message.text, "hola"),
            Ok(_) => panic!("a node past the limit was listed"),
            Err(error) => panic!("the session ended: {error}"),
        }
        assert_eq!(gateway.list_nodes().await, [1]);
    }
}
