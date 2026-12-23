//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
var $code : Integer
var $text; $result : Text
$area.clear()
PV SET CELL NUM VALUE($area.ref; 0; 1; 5)
PV GET LAST ERROR($area.ref; $code; $text)
$result:="PV GET LAST ERROR: "+String($code)+" "+$text
// ViewKit collects errors and goes on
$area.range("Nowhere").value:=5
$area.range("A1").color("nonsense").value:="written all the same"
$result+=Char(Line feed)+"cs.ViewKit: "+$area.errors.extract("message").join(", ")
$area.clearErrors()
return $result
