//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// 100,000 cells. Arrays take one call for a column, cells one call each.
var $i; $start; $time : Integer
ARRAY REAL($numbers; 50000)
ARRAY TEXT($texts; 50000)
For ($i; 1; 50000)
	$numbers{$i}:=$i/7
	$texts{$i}:="Row "+String($i)
End for 
$area.clear()
$start:=Milliseconds
PV ARRAY TO CELLS($area.ref; pv to the bottom; 1; 1; 1; $texts)
PV ARRAY TO CELLS($area.ref; pv to the bottom; 2; 1; 1; $numbers)
$area.range("D1").formula:="=Sum(B1:B50000)"
$time:=Milliseconds-$start
return "100,000 cells and their sum in "+String($time)+" ms: "+$area.range("D1").text
