//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// The same with the commands of 4D View. Code written for the 2004 plug-in looks like this.
var $ref; $row; $format : Integer
$ref:=$area.ref
PV EXECUTE COMMAND($ref; pv cmd file new)
PV SET CELL TEXT VALUE($ref; 1; 1; "Budget")  // column first, then row
PV SET CELL TEXT VALUE($ref; 1; 3; "Travel")
PV SET CELL NUM VALUE($ref; 2; 3; 1200)
PV SET CELL NUM VALUE($ref; 3; 3; 860.5)
PV SET CELL FORMULA($ref; 4; 3; "=B3-C3")
PV SET RANGE PROPERTY($ref; 1; 1; 1; 1; pv style text bold; pv value on)
PV SET RANGE PROPERTY($ref; 1; 1; 1; 1; pv style text size; 18)
$format:=PV Add format($ref; "###,##0.00")
PV SET RANGE PROPERTY($ref; 2; 3; 4; 3; pv style format num; $format)
return "D3 is "+String(PV Get cell num value($ref; 4; 3))
