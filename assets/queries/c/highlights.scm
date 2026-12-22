; Uyawa Tree-sitter highlights query for C
(comment) @comment
(string_literal) @string
(system_lib_string) @string
(char_literal) @string
(number_literal) @number
(true) @constant
(false) @constant
(null) @constant

(primitive_type) @type
(type_identifier) @type
(sized_type_specifier) @type

(call_expression function: (identifier) @function)
(function_declarator declarator: (identifier) @function)
(field_identifier) @property

(preproc_include) @macro
(preproc_def) @macro
(preproc_ifdef) @macro
(preproc_if) @macro
(preproc_else) @macro
(preproc_endif) @macro

[
  "break" "case" "const" "continue" "default" "do" "else" "enum"
  "extern" "for" "goto" "if" "inline" "return" "sizeof" "static"
  "struct" "switch" "typedef" "union" "volatile" "while"
] @keyword
