//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// Dynamic columns show the current selection. Nothing is copied: scrolling reads the records.
$area.clear()
ALL RECORDS([Sales])
ORDER BY([Sales]; [Sales]day)
ARRAY LONGINT($tables; 0)
ARRAY LONGINT($fields; 0)
ARRAY TEXT($methods; 0)
var $field : Pointer
var $c : Integer
For each ($c; [Field(->[Sales]product); Field(->[Sales]quantity); Field(->[Sales]price)])
	APPEND TO ARRAY($tables; Table(->[Sales]))
	APPEND TO ARRAY($fields; $c)
	APPEND TO ARRAY($methods; "")
End for each 
PV ADD DYNAMIC FIELDS($area.ref; Table(->[Sales]); $tables; $fields; $methods)
PV SET COLUMN HEADER($area.ref; 1; "Product")
PV SET COLUMN HEADER($area.ref; 2; "Quantity")
PV SET COLUMN HEADER($area.ref; 3; "Price")
return String(Records in selection([Sales]))+" records, "+String($area.range("A1").text)+" first"
