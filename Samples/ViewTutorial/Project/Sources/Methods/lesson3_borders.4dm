//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
$area.clear()
$area.range("B2:D5").border("all"; pv border style half; "#9AA5B1")
$area.range("B2:D5").border("frame"; pv border style 2; "#1F2933")
$area.range("B7:D7").border("bottom"; pv border style 111; "#C2334D")
$area.range("F2:F5").border(["left"; "right"]; pv border style 1; "#2E8540")
$area.range("B2:D2").values:=[["Q1"; "Q2"; "Q3"]]
$area.range("B2:D2").bold().align("center").fill("#EAF2FB")
return "all, frame, inside, or single edges."
