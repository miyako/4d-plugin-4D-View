//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// Arrays are the fastest way in and out for many cells.
$area.clear()
ARRAY TEXT($products; 0)
ARRAY REAL($amounts; 0)
ALL RECORDS([Sales])
SELECTION TO ARRAY([Sales]product; $products; [Sales]amount; $amounts)
SORT ARRAY($amounts; $products; <)
PV ARRAY TO CELLS($area.ref; pv to the bottom; 1; 2; 1; $products)  // 1: numbers stay numbers
PV ARRAY TO CELLS($area.ref; pv to the bottom; 2; 2; 1; $amounts)
$area.range("A1:B1").values:=[["Product"; "Amount"]]
$area.range("A1:B1").bold()
ARRAY REAL($back; 0)
PV CELLS TO ARRAY($area.ref; pv to the bottom; 2; 2; $back; Size of array($amounts))
return String(Size of array($back))+" amounts read back, the first is "+String($back{1})
