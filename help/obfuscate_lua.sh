#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: ./obfuscate_lua.sh -i <input.lua> -o <output.lua> [--strip-comments] [--rename-locals]

Options:
  -i, --input          Path to source Lua file
  -o, --output         Path to write obfuscated Lua file
  --strip-comments     Remove -- single-line and --[=*[ ... ]=*] block comments first
  --rename-locals      Rename local variables to _0x... identifiers (best-effort)
  -h, --help           Show this help
EOF
}

INPUT=""
OUTPUT=""
STRIP_COMMENTS=0
RENAME_LOCALS=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    -i|--input)
      INPUT="${2:-}"
      shift 2
      ;;
    -o|--output)
      OUTPUT="${2:-}"
      shift 2
      ;;
    --strip-comments)
      STRIP_COMMENTS=1
      shift
      ;;
    --rename-locals)
      RENAME_LOCALS=1
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "Unknown option: $1" >&2
      usage
      exit 1
      ;;
  esac
done

if [[ -z "$INPUT" ]] || [[ -z "$OUTPUT" ]]; then
  echo "Error: both --input and --output are required." >&2
  usage
  exit 1
fi

if [[ ! -f "$INPUT" ]]; then
  echo "Error: input file not found: $INPUT" >&2
  exit 1
fi

mkdir -p "$(dirname "$OUTPUT")"

PY_CODE=$(cat <<'EOF'
import hashlib, re, sys

input_path, output_path = sys.argv[1], sys.argv[2]
strip_comments = sys.argv[3] == "1"
rename_locals = sys.argv[4] == "1"

with open(input_path, "rb") as f:
    raw = f.read()

if strip_comments or rename_locals:
    src = raw.decode("utf-8")

    token_pattern = (
        r'"(?:\\\\|\\.|[^"\\\r\n])*"'
        r"|'(?:\\\\|\\.|[^'\\\r\n])*'"
        r"|--\[(=*)\[[\s\S]*?\]\1\]"
        r"|\[(=*)\[[\s\S]*?\]\2\]"
        r"|--[^\r\n]*"
    )

    if strip_comments:
        comment_re = re.compile(token_pattern)
        def strip_repl(m):
            tok = m.group(0)
            if tok.startswith("--[[") or re.match(r"^--\[=+\[", tok):
                return " "
            if tok.startswith("--"):
                return ""
            return tok
        src = comment_re.sub(strip_repl, src)

    if rename_locals:
        keywords = {
            "and", "break", "do", "else", "elseif", "end", "false", "for",
            "function", "goto", "if", "in", "local", "nil", "not", "or",
            "repeat", "return", "then", "true", "until", "while",
        }
        mapping = {}
        for m in re.finditer(
            r"\blocal\s+([A-Za-z_][A-Za-z0-9_]*(?:\s*,\s*[A-Za-z_][A-Za-z0-9_]*)*)",
            src,
        ):
            for part in m.group(1).split(","):
                ident = part.strip()
                if ident and ident not in keywords and ident not in mapping:
                    h = hashlib.sha256(ident.encode("utf-8")).hexdigest()[:8]
                    mapping[ident] = f"_0x{h}"

        if mapping:
            # Skip strings/comments/dot-property accesses when renaming identifiers
            ident_re = re.compile(
                token_pattern + r"|(?<!\.)\b[A-Za-z_][A-Za-z0-9_]*\b"
            )
            def rename_repl(m):
                tok = m.group(0)
                if tok.startswith(('"', "'", "[", "--")):
                    return tok
                return mapping.get(tok, tok)
            src = ident_re.sub(rename_repl, src)

    raw = src.encode("utf-8")

escapes = [f"\\{b:03d}" for b in raw]
step = 240 # 240 is a multiple of 4 (60 escapes per chunk)
chunks = ["".join(escapes[i:i + step]) for i in range(0, len(escapes), step)]
joined = '"\n.. "'.join(chunks)

loader = f'''local _loader = load or loadstring
local _chunk = _loader("{joined}")
if not _chunk then
  error("Failed to load obfuscated Lua chunk")
end
return _chunk()
'''

with open(output_path, "w", encoding="utf-8") as f:
    f.write(loader)
EOF
)

python3 -c "$PY_CODE" "$INPUT" "$OUTPUT" "$STRIP_COMMENTS" "$RENAME_LOCALS"