//%attributes = {"invisible":true}
// A calculated column read by the component: its variables are not the project's
var $other : cs.ViewKit.Area
ARRAY LONGINT($tables; 2)
ARRAY LONGINT($fields; 2)
ARRAY TEXT($methods; 2)
ALL RECORDS([People])
$fields{1}:=Is real
$fields{2}:=Is text
$methods{1}:="view_column"
$methods{2}:="view_column"
$other:=cs.ViewKit.Area.new()
PV ADD DYNAMIC FIELDS($other.ref; 2; $tables; $fields; $methods)
check($other.range("A2").value=3; "calculated number "+$other.range("A2").text)
check($other.range("B2").value="Row 2"; "calculated text "+$other.range("B2").text)
$other.close()
