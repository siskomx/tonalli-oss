//! Short answers for the small screen of a connected CYD board: the loaded AI model, or passages from the books.
//! Errors are the reason codes the board translates: "model", "busy" and "none".
use std::sync::Arc;

use axum::{extract::State, http::StatusCode, Json};
use serde_json::Value;

use super::{chat, grounding, ChatRequest, ServerState};

const MAX_ANSWER: usize = 1000;

fn clip(text: &str, limit: usize) -> String {
    if text.len() <= limit {
        return text.to_owned();
    }
    let end = (0..=limit - 3)
        .rev()
        .find(|i| text.is_char_boundary(*i))
        .unwrap_or(0);
    format!("{}…", text[..end].trim_end())
}
/// The board shows one plain paragraph.
fn plain(text: &str) -> String {
    let text = match text.rsplit_once("</think>") {
        Some((_, answer)) => answer,
        None => text,
    };
    text.replace(['*', '#', '`'], "")
        .split_whitespace()
        .collect::<Vec<_>>()
        .join(" ")
}
/// Joins the answer out of the private chat stream; `None` if it ended with an error.
fn collect(stream: &str) -> Option<String> {
    let mut answer = String::new();
    for line in stream.lines().filter_map(|l| l.strip_prefix("data: ")) {
        let event: Value = serde_json::from_str(line).ok()?;
        if event["error"] == true {
            return None;
        }
        answer.push_str(event["message"]["content"].as_str().unwrap_or(""));
    }
    Some(plain(&answer)).filter(|a| !a.is_empty())
}

pub(in crate::server) async fn reply(
    state: Arc<ServerState>,
    kind: char,
    question: String,
) -> Result<String, &'static str> {
    if question.is_empty() {
        return Err("none");
    }
    if kind == 'B' {
        return tokio::task::spawn_blocking(move || books(&state, &question))
            .await
            .map_err(|_| "busy")?;
    }
    let model = state.ai.snapshot().map_err(|_| "model")?.0;
    if crate::ai::is_translation_model(&model) {
        return Err("model");
    }
    let mut id = [0u8; 8];
    getrandom::fill(&mut id).map_err(|_| "busy")?;
    let request = ChatRequest {
        request_id: format!("board-{:x}", u64::from_le_bytes(id)),
        model,
        messages: vec![crate::ai::ChatMessage {
            role: "user".into(),
            content: format!(
                "Answer in the language of the question, in at most three short sentences.\n\n{question}"
            ),
        }],
        max_tokens: 200,
        pack: None,
        translate_to: None,
    };
    let response = chat(State(state), Ok(Json(request))).await;
    if response.status() != StatusCode::OK {
        return Err("busy");
    }
    let bytes = axum::body::to_bytes(response.into_body(), 256 * 1024)
        .await
        .map_err(|_| "busy")?;
    let answer = collect(&String::from_utf8_lossy(&bytes)).ok_or("busy")?;
    Ok(clip(&answer, MAX_ANSWER))
}

/// The best passage of each of up to three books that have article search.
fn books(state: &ServerState, question: &str) -> Result<String, &'static str> {
    let mut packs: Vec<_> = state
        .registry
        .indexes
        .read()
        .map_err(|_| "busy")?
        .keys()
        .map(|id| id.as_str().to_owned())
        .collect();
    packs.sort();
    let found: Vec<_> = packs
        .into_iter()
        .filter_map(|pack| {
            grounding::sources(&state.registry, pack, question)
                .ok()?
                .into_iter()
                .next()
        })
        .take(3)
        .collect();
    if found.is_empty() {
        return Err("none");
    }
    let each = MAX_ANSWER / found.len() - 3;
    Ok(found
        .iter()
        .map(|(title, excerpt)| clip(&plain(&format!("{title}: {excerpt}")), each))
        .collect::<Vec<_>>()
        .join(" / "))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn answers_are_plain_short_and_never_half_characters() {
        let stream = "data: {\"message\":{\"content\":\"<think>hm</think>**Un** nudo\\n\"},\"done\":false}\n\ndata: {\"message\":{\"content\":\"fijo\"},\"done\":true}\n\n";
        assert_eq!(collect(stream).as_deref(), Some("Un nudo fijo"));
        assert_eq!(collect("data: {\"error\":true}\n\n"), None);
        let long = clip(&"ñ".repeat(900), MAX_ANSWER);
        assert!(long.len() <= MAX_ANSWER && long.ends_with("ñ…"));
    }
}
