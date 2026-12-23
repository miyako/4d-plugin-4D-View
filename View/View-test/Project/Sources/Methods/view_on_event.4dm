//%attributes = {"invisible":true}
#DECLARE($area : Integer; $event : Integer; $modifiers : Integer; $column : Integer; $row : Integer; $key : Integer) : Boolean
var viewEvents : Collection
viewEvents.push([$area; $event; $column; $row])
return ($event=pv on active cell changed) & ($row=99)  // True: refused
