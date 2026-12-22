; Uyawa Tree-sitter highlights query for Rust
(line_comment) @comment
(block_comment) @comment
(string_literal) @string
(raw_string_literal) @string
(char_literal) @string
(integer_literal) @number
(float_literal) @number
(boolean_literal) @constant

(primitive_type) @type
(type_identifier) @type
(function_item name: (identifier) @function)
(call_expression function: (identifier) @function)
(macro_invocation macro: (identifier) @macro)
(field_identifier) @property

[
  "as" "async" "await" "break" "const" "continue" "crate" "else"
  "enum" "extern" "fn" "for" "if" "impl" "in" "let" "loop" "match"
  "mod" "move" "mut" "pub" "ref" "return" "self" "static" "struct"
  "super" "trait" "type" "unsafe" "use" "where" "while"
] @keyword
