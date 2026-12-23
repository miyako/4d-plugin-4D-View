//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
$area.clear()
$area.range("A1").value:="A text"
$area.range("A2").value:=1234.5
$area.range("A3").value:=Add to date(!00-00-00!; 2026; 2; 28)
$area.range("A4").time(?14:30:00?)
$area.range("A5").value:=True
$area.range("A6").value:="=1+1"  // .value never makes a formula: use .formula
$area.range("A7").formula:="=1+1"
$area.range("A1:A7").align("left").width(200)
// Read them back with their types
var $v : Variant
var $types : Collection
$types:=[]
For each ($v; $area.range("A1:A7").column)
	$types.push(Value type($v))
End for each 
return "Value types: "+$types.join(", ")
