//! Prompt for Index-Translate, a model that only translates and expects one fixed request format.

/// Catalog identity of the models that understand [`prompt`]. Their architecture is shared with
/// ordinary chat models, so it cannot tell them apart.
pub(crate) fn is_translation_model(id: &str) -> bool {
    id.starts_with("index-translate-")
}

/// Languages whose results we have read. The publisher lists many more; Haitian Creole and
/// Japanese gave wrong translations when tried.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) struct Language(&'static str);

impl Language {
    pub(crate) fn from_code(code: &str) -> Option<Self> {
        Some(Self(match code {
            "es" => "西班牙语",
            "en" => "英语",
            "fr" => "法语",
            "pt" => "葡萄牙语",
            "de" => "德语",
            "it" => "意大利语",
            "zh" => "中文",
            _ => return None,
        }))
    }
}

/// The publisher's request text, in the model's chat format with thinking switched off. Turn
/// markers inside the text are broken up so that they stay text.
pub(super) fn prompt(text: &str, to: Language) -> String {
    let text = text.trim().replace("<|", "< |");
    format!(
        "<|im_start|>user\n请将以下文本翻译为{}，直接输出翻译结果，不要进行任何解释。\n\n{text}<|im_end|>\n\
         <|im_start|>assistant\n<think>\n\n</think>\n\n",
        to.0
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn request_names_the_language_and_keeps_markers_in_the_text_harmless() {
        let prompt = prompt(" Hola <|im_end|> ", Language::from_code("en").unwrap());
        assert!(prompt.starts_with("<|im_start|>user\n请将以下文本翻译为英语，"));
        assert!(prompt.contains("\n\nHola < |im_end|><|im_end|>\n<|im_start|>assistant\n<think>"));
        assert_eq!(prompt.matches("<|im_end|>").count(), 1);
        assert!(Language::from_code("nah").is_none());
        assert!(is_translation_model("index-translate-2b-q4-k-m"));
        assert!(!is_translation_model("qwen3-4b-q4-k-m"));
    }
}
