//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
lesson4_fill($area)
$area.range("A4:E15").sort("E"; "desc")
$area.range("A4:E6").fill("#FFF3D6")
return "The three largest sales are on top. The formulas stay below the table."
