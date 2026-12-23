//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// One line for each region, computed from the records.
$area.clear()
ALL RECORDS([Sales])
ORDER BY([Sales]; [Sales]region)
ARRAY LONGINT($operators; 2)
ARRAY LONGINT($tables; 2)
ARRAY LONGINT($fields; 2)
ARRAY LONGINT($break; 1)
$break{1}:=Field(->[Sales]region)
$operators{1}:=pv report function sum
$operators{2}:=pv report function average
$tables{1}:=Table(->[Sales])
$tables{2}:=Table(->[Sales])
$fields{1}:=Field(->[Sales]quantity)
$fields{2}:=Field(->[Sales]amount)
$area.range("A1:C1").values:=[["Region"; "Pieces"; "Average amount"]]
PV REPORT MANY($area.ref; 1; 2; Table(->[Sales]); Table(->[Sales]); $break; $operators; $tables; $fields; 0; 0; "#")
$area.range("A1:C1").bold().width(120)
$area.range("C2:C5").format("###,##0.00")
return "# in the title is the value of the region."
