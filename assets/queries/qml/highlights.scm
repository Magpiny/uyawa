; QML / Qt Quick syntax highlight query for Uyawa

(comment) @comment

[
  "import"
  "as"
  "pragma"
  "property"
  "readonly"
  "default"
  "required"
  "alias"
  "signal"
  "component"
  "enum"
  "function"
  "var"
  "let"
  "const"
  "return"
  "if"
  "else"
  "for"
  "while"
  "switch"
  "case"
  "break"
  "continue"
  "new"
] @keyword

[
  (true)
  (false)
  (null)
  (undefined)
] @constant

(string) @string
(number) @number
(ui_object_definition type_name: (identifier) @type)
(ui_property name: (identifier) @property)
(ui_binding name: (identifier) @property)
(function_declaration name: (identifier) @function)
(call_expression function: (identifier) @function)
