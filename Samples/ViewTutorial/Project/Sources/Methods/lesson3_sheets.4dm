//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// A style sheet: change it once and every cell that uses it follows. There is no class for it.
var $style; $ref; $i : Integer
$ref:=$area.ref
$area.clear()
$style:=PV Add style($ref; "Heading")
PV SET STYLE PROPERTY($ref; $style; pv style text bold; pv value on)
PV SET STYLE PROPERTY($ref; $style; pv style text size; 16)
PV SET STYLE PROPERTY($ref; $style; pv style color text odd; 0x001F6FB4)
PV SET STYLE PROPERTY($ref; $style; pv style color text even; 0x001F6FB4)
For ($i; 0; 2)
	$area.range(1; 1+($i*4)).value:="Chapter "+String($i+1)
	PV SET CELL PROPERTY($ref; 1; 1+($i*4); pv style based on; $style)
	$area.range(1; 2+($i*4)).value:="Some text"
End for 
PV SET STYLE PROPERTY($ref; $style; pv style text italic; pv value on)  // all three change
return "Three headings share one style sheet."
