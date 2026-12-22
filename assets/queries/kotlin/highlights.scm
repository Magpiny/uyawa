; Uyawa Tree-sitter highlights query for Kotlin
(line_comment) @comment
(multiline_comment) @comment
(line_string_literal) @string
(multi_line_string_literal) @string
(integer_literal) @number
(real_literal) @number
(boolean_literal) @constant
(null_literal) @constant
(type_identifier) @type
(function_declaration (simple_identifier) @function)

[
  "as" "break" "class" "continue" "do" "else" "for" "fun" "if" "in"
  "interface" "is" "object" "package" "return" "super" "this" "throw"
  "try" "typealias" "val" "var" "when" "while" "import" "override" "data"
] @keyword
