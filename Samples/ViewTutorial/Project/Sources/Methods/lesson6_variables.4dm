//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// Linked cells: the variable changes the cell, and typing in the cell changes the variable.
$area.clear()
view_discount:=15
$area.range("A1:A3").column:=["Price"; "Discount %"; "You pay"]
$area.range("B1").value:=200
$area.range("B2").bind("view_discount").fill("#FFF3D6")
$area.range("B3").formula:="=B1*(1-(B2/100))"
view_discount:=20
PV REDRAW($area.ref)  // reads the variables again
return "Now "+$area.range("B3").text
