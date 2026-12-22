; Uyawa Tree-sitter highlights query for C++
(comment) @comment
(string_literal) @string
(raw_string_literal) @string
(system_lib_string) @string
(char_literal) @string
(number_literal) @number
(true) @constant
(false) @constant
(nullptr) @constant

(primitive_type) @type
(type_identifier) @type
(namespace_identifier) @type

(call_expression function: (identifier) @function)
(call_expression function: (field_expression field: (field_identifier) @function))
(function_declarator declarator: (identifier) @function)
(field_identifier) @property

(preproc_include) @macro
(preproc_def) @macro

[
  "auto" "break" "case" "catch" "class" "concept" "const" "consteval"
  "constexpr" "continue" "default" "delete" "do" "else" "enum"
  "explicit" "for" "if" "inline" "namespace" "new" "noexcept"
  "override" "private" "protected" "public" "requires" "return"
  "sizeof" "static" "struct" "switch" "template" "this" "throw"
  "try" "typename" "using" "virtual" "while"
] @keyword
