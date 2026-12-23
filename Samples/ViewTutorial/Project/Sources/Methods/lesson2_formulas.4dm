//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
$area.clear()
$area.range("A1:C1").values:=[["Price"; "Quantity"; "Total"]]
$area.range("A2:B5").values:=[[12.5; 4]; [80; 1]; [3.2; 25]; [45; 3]]
$area.range("C2:C5").formula:="=A2*B2"
$area.range("A7").value:="Sum"
$area.range("C7").formula:="=Sum(C2:C5)"
$area.range("A8").value:="Average"
$area.range("C8").formula:="=Average(C2:C5)"
$area.range("A9").value:="Over 200?"
$area.range("C9").formula:="=If(C7>200;\"yes\";\"no\")"  // a semicolon between parameters, as in 4D
$area.range("A1:C1").bold()
$area.range("A2:C8").format("###,##0.00")
return "Change a price: everything below follows. C7 = "+$area.range("C7").text
