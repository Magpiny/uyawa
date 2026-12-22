; Uyawa Tree-sitter highlights query for JavaScript
(comment) @comment
(string) @string
(template_string) @string
(number) @number
(true) @constant
(false) @constant
(null) @constant
(undefined) @constant

(function_declaration name: (identifier) @function)
(call_expression function: (identifier) @function)
(property_identifier) @property

[
  "async" "await" "break" "case" "catch" "class" "const" "continue"
  "default" "delete" "do" "else" "export" "extends" "finally" "for"
  "from" "function" "if" "import" "in" "instanceof" "let" "new"
  "of" "return" "static" "switch" "this" "throw" "try" "typeof"
  "var" "void" "while" "yield"
] @keyword
