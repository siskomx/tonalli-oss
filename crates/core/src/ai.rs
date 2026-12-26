//! Optional local AI. Internal model paths must already be checksum-verified,
//! immutable app-owned installations; this is the same caller contract as
//! `pack_open_internal`, never a guess based on a path's spelling.

mod answer;
mod embedding;
mod generation;
use crate::gguf;
mod memory;
mod model;
mod rerank;
mod translation;

pub use answer::{
    answer, finish_answer, prepare_answer, Answer, AnswerFlags, AnswerOutcome, AnswerRequest,
    AnswerSource, AnswerTimings, PreparedAnswer,
};
pub use embedding::embed;
pub use generation::{
    cancel, generate, generate_chat, ChatMessage, GenId, GenerationEnd, GenerationEvent,
    GenerationStats, TokenSink,
};
pub(crate) use generation::{translate, validate_messages};
pub use model::{
    load_internal, load_managed, require_internal_storage, AiHandle, ModelInfo, ModelKind,
};
pub use rerank::{rerank, RerankHit};
pub(crate) use translation::{is_translation_model, Language};

/// Memory a model needs before it can be loaded on this platform.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct MemoryRequirement {
    /// Total memory of the device.
    pub device_bytes: u64,
    /// Memory that must be unused when loading.
    pub free_bytes: u64,
}

pub fn memory_requirement(file_bytes: u64) -> Option<MemoryRequirement> {
    memory::Policy::PLATFORM.requirement(file_bytes)
}

pub fn device_memory() -> Option<u64> {
    memory::snapshot().ok().map(|memory| memory.total)
}
