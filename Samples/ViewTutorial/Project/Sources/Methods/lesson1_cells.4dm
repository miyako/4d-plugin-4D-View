//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// range() takes an address, a name, or column and row numbers.
$area.clear()
$area.range("A1").value:="Budget"
$area.range("A3:D3").values:=[["Item"; "Plan"; "Spent"; "Left"]]
$area.range("A4:C6").values:=[["Travel"; 1200; 860.5]; ["Hardware"; 3000; 3140]; ["Training"; 800; 0]]
$area.range("D4:D6").formula:="=B4-C4"  // the cells below get =B5-C5 and =B6-C6
$area.range("A1").font("Arial"; 18).bold().height(28)
$area.range("A3:D3").bold().fill("#1F6FB4").color("#FFFFFF")
$area.range("B4:D6").format("###,##0.00;-###,##0.00").color("#202020"; "#C2334D")
return "Four columns, three rows, three formulas."
