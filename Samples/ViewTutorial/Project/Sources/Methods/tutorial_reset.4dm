//%attributes = {}
// The area as it is when a form opens: lessons 7 and 8 change it.
#DECLARE($area : cs.ViewKit.Area)
var $p : Integer
PV SET COMMAND STATUS($area.ref; 0; 1)
PV ON COMMAND($area.ref; pv cmd file save; "")
PV ON EVENT($area.ref; pv on cell value changed; "")
PV ON EVENT($area.ref; pv on double clicked; "")
PV SET AREA PROPERTY($area.ref; pv input trigger; pv trigger input key+pv trigger input on enter+pv trigger on double click)
PV SET AREA PROPERTY($area.ref; pv select mode; pv select multiple cells)
While (PV Get area property($area.ref; pv hor pane count)>1)
	PV REMOVE HOR SPLITTER($area.ref; 1)
End while 
For each ($p; [pv show menu bar; pv show standard toolbar; pv show style toolbar; pv show formula toolbar; pv show column headers; pv show row headers; pv show vert grid; pv show hor grid])
	PV SET AREA PROPERTY($area.ref; $p; 1)
End for each 
$area.clearErrors()
