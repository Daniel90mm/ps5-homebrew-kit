"""The Bonsai model's own BPE tokenizer and chat template, rebuilt from the GGUF's metadata."""

ANSWER = "<|im_start|>assistant\n<think>\n\n</think>\n\n"      # after the messages: an answer without thinking


def message(role, content):
    return f"<|im_start|>{role}\n{content}<|im_end|>\n"


class Tokens:
    """The model's own BPE tokenizer, rebuilt from the file's vocabulary and merges."""

    def __init__(self, meta):
        from tokenizers import AddedToken, Regex, Tokenizer, decoders, models, pre_tokenizers
        words = meta["tokenizer.ggml.tokens"]
        kinds = meta["tokenizer.ggml.token_type"]
        assert meta["tokenizer.ggml.pre"] == "qwen35"
        merges = [tuple(m.split(" ", 1)) for m in meta["tokenizer.ggml.merges"]]
        tok = Tokenizer(models.BPE({w: i for i, w in enumerate(words) if kinds[i] == 1}, merges))
        pattern = (r"(?:'[sS]|'[tT]|'[rR][eE]|'[vV][eE]|'[mM]|'[lL][lL]|'[dD])|[^\r\n\p{L}\p{N}]?[\p{L}\p{M}]+|"
                   r"\p{N}| ?[^\s\p{L}\p{M}\p{N}]+[\r\n]*|\s*[\r\n]+|\s+(?!\S)|\s+")
        tok.pre_tokenizer = pre_tokenizers.Sequence([
            pre_tokenizers.Split(Regex(pattern), behavior="isolated"),
            pre_tokenizers.ByteLevel(add_prefix_space=False, use_regex=False)])
        tok.decoder = decoders.ByteLevel()
        special = [(i, w) for i, w in enumerate(words) if kinds[i] != 1 and i < len(words)]
        self.ids = {w: i for i, w in special}
        tok.add_special_tokens([AddedToken(w, normalized=False) for i, w in special])
        for i, w in special:
            assert tok.token_to_id(w) == i, (w, i, tok.token_to_id(w))
        self.tok = tok

    def encode(self, text):
        return self.tok.encode(text, add_special_tokens=False).ids

    def decode(self, ids):
        return self.tok.decode(ids, skip_special_tokens=False)

    def chat(self, question):
        """The file's chat template for one user message with thinking off."""
        return self.encode(message("user", question) + ANSWER)
