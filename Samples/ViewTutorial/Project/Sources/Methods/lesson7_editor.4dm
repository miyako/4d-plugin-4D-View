//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
var $p : Integer
lesson4_fill($area)
For each ($p; [pv show menu bar; pv show standard toolbar; pv show numbers toolbar; pv show style toolbar; pv show formula toolbar; pv show column headers; pv show row headers])
	PV SET AREA PROPERTY($area.ref; $p; 1)
End for each 
return "Menus, tools, the formula bar: people can do everything that code can."
