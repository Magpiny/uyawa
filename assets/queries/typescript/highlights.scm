; Uyawa Tree-sitter highlights query for TypeScript
(comment) @comment
(string) @string
(template_string) @string
(number) @number
(true) @constant
(false) @constant
(null) @constant
(undefined) @constant

(type_identifier) @type
(predefined_type) @type
(function_declaration name: (identifier) @function)
(call_expression function: (identifier) @function)
(property_identifier) @property

[
  "abstract" "as" "async" "await" "break" "case" "catch" "class"
  "const" "continue" "declare" "default" "else" "enum" "export"
  "extends" "finally" "for" "from" "function" "if" "implements"
  "import" "in" "interface" "keyof" "let" "namespace" "new" "of"
  "private" "protected" "public" "readonly" "return" "static"
  "switch" "this" "throw" "try" "type" "typeof" "var" "while"
] @keyword
