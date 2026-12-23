//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// $ keeps the row or column when a formula is copied. A name does it for one cell.
$area.clear()
$area.range("A1:B1").values:=[["Tax"; 0.1]]
$area.range("B1").name("tax").format("0.00")
$area.range("A3:D3").values:=[["Net"; "with $"; "with the name"; "both"]]
$area.range("A4:A7").column:=[100; 250; 80; 1200]
$area.range("B4:B7").formula:="=A4*(1+B$1)"
$area.range("C4:C7").formula:="=A4*(1+tax)"
$area.range("D4:D7").formula:="=B4=C4"
$area.range("A3:D3").bold().width(110)
return "C7 is "+$area.range("C7").formula+" = "+$area.range("C7").text
