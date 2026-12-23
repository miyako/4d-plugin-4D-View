//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// Buttons, check boxes and menus in cells.
var $ref : Integer
$ref:=$area.ref
$area.clear()
view_express:=1
ARRAY TEXT(view_sizes; 3)
view_sizes{1}:="Small"
view_sizes{2}:="Medium"
view_sizes{3}:="Large"
view_sizes:=2
$area.range("A1:A3").column:=["Delivery"; "Size"; "Order"]
PV SET CELL CONTROL($ref; 2; 1; pv control check box; "view_express"; ""; "Express")
PV SET CELL CONTROL($ref; 2; 2; pv control drop down; "view_sizes"; ""; "")
PV SET CELL CONTROL($ref; 2; 3; pv control push button; ""; "tutorial_button"; "Send")
$area.range("C1").formula:="=If(B1=1;\"+ 12.00\";\"free\")"
$area.range("B1:C1").width(130)
return "Click the box: C1 follows. Send calls the method tutorial_button."
