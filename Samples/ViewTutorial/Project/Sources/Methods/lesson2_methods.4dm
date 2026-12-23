//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// A formula can call a project method and read a process variable.
$area.clear()
view_rate:=1.08
$area.range("A1:C1").values:=[["Euro"; "Dollar"; "In words"]]
$area.range("A2:A4").column:=[10; 250; 1999]
$area.range("B2:B4").formula:="=A2*view_rate"
$area.range("C2:C4").formula:="=tutorial_words(A2)"
$area.range("A1:C1").bold()
$area.range("B2:B4").format("###,##0.00")
$area.range("C1").width(180)
return "C3: "+$area.range("C3").text
