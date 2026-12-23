//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// A calculated column: a method fills an array for the rows on screen.
lesson5_fields($area)
ARRAY LONGINT($tables; 1)
ARRAY LONGINT($fields; 1)
ARRAY TEXT($methods; 1)
$tables{1}:=0  // 0: calculated
$fields{1}:=Is real
$methods{1}:="tutorial_total"
PV ADD DYNAMIC FIELDS($area.ref; Table(->[Sales]); $tables; $fields; $methods)
PV SET COLUMN HEADER($area.ref; 4; "Total")
$area.range("D:D").format("###,##0.00").bold()
return "D1 = "+$area.range("B1").text+" × "+$area.range("C1").text+" = "+$area.range("D1").text
