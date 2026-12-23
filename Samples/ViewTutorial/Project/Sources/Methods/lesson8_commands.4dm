//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// Replace or switch off what a menu does.
lesson4_fill($area)
PV ON COMMAND($area.ref; pv cmd file save; "tutorial_save")
PV SET COMMAND STATUS($area.ref; pv cmd file open; 0)
var $status; $checkbox : Integer
var $name : Text
PV GET COMMAND STATUS($area.ref; pv cmd file open; $status; $checkbox; $name)
return $name+" is off. Save goes to the method tutorial_save, which stores the sheet in a record."
