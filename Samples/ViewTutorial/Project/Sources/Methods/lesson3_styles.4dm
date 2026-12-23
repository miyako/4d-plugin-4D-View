//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
$area.clear()
$area.range("A1").value:="Fonts, colors and alignment"
$area.range("A1").font("Arial"; 20).bold().italic().height(30)
$area.range("A3:C3").values:=[["left"; "center"; "right"]]
$area.range("A3").align("left")
$area.range("B3").align("center")
$area.range("C3").align("right")
$area.range("A4:C4").values:=[["bold"; "italic"; "underline"]]
$area.range("A4").bold()
$area.range("B4").italic()
$area.range("C4").underline()
$area.range("A6:C12").fill("#FFFFFF"; "#EAF2FB")  // every other row
$area.range("A6").value:="A long text wraps inside its cell when you ask for it."
$area.range("A6").wrap().align("left"; "top")
$area.range("A6").height(54)
$area.range("A:C").width(150)
return "Each call returns the range, so calls can follow each other."
