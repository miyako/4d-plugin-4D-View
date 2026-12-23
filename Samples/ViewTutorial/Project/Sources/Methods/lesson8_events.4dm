//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// A method sees what the user does, and can refuse it.
$area.clear()
$area.range("A1:B1").values:=[["Item"; "Quantity (1 to 100)"]]
$area.range("A2:A4").column:=["Pencils"; "Paper"; "Ink"]
$area.range("B2:B4").fill("#FFF3D6")
$area.range("B1").width(150)
PV ON EVENT($area.ref; pv on cell value changed; "tutorial_changed")
PV ON EVENT($area.ref; pv on double clicked; "tutorial_changed")
return "Type 500 in B2: it is refused, and a message says why. Run another step to leave."
