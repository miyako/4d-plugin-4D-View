//%attributes = {}
// Creates the sample data on first run, or again with $reset: a year of sales.
#DECLARE($reset : Boolean)
var $sale : cs.SalesEntity
var $row : Collection
var $prices : Object
var $month : Integer
If ($reset)
	ds.Sales.all().drop()
End if 
If (ds.Sales.all().length=0)
	$prices:={Chair: 129.9; Desk: 349; Lamp: 42.5; Shelf: 89}
	For each ($row; [["North"; "Desk"; 4]; ["South"; "Lamp"; 25]; ["East"; "Chair"; 12]; ["West"; "Shelf"; 7]; \
		["North"; "Chair"; 16]; ["South"; "Desk"; 3]; ["East"; "Lamp"; 40]; ["West"; "Chair"; 6]; \
		["North"; "Shelf"; 10]; ["South"; "Chair"; 9]; ["East"; "Desk"; 5]; ["West"; "Lamp"; 18]])
		$month+=1
		$sale:=ds.Sales.new()
		$sale.region:=$row[0]
		$sale.product:=$row[1]
		$sale.quantity:=$row[2]
		$sale.price:=$prices[$row[1]]
		$sale.amount:=$sale.quantity*$sale.price
		$sale.day:=Add to date(!00-00-00!; 2026; $month; 15)
		$sale.save()
	End for each 
End if 
