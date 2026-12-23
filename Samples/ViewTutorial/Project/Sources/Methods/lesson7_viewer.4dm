//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// A plain table to look at.
var $p : Integer
lesson4_fill($area)
For each ($p; [pv show menu bar; pv show standard toolbar; pv show numbers toolbar; pv show style toolbar; pv show borders toolbar; pv show formula toolbar; pv show column headers; pv show row headers; pv show vert grid])
	PV SET AREA PROPERTY($area.ref; $p; 0)
End for each 
PV SET AREA PROPERTY($area.ref; pv input trigger; pv trigger none)  // nothing starts an entry
PV SET AREA PROPERTY($area.ref; pv select mode; pv select multiple rows)
return "No bars, no typing, whole rows are selected. Your code still can."
