//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
var $file : 4D.File
$file:=tutorial_output().file("sales.xlsx")
lesson4_fill($area)
$area.save($file)
$area.range("A1").value:="Changed after saving"
$area.open($file; {trust: True})  // without trust, formulas of a file cannot call your methods
return "Open Output/sales.xlsx in Excel: it is an ordinary workbook. A1: "+$area.range("A1").text
