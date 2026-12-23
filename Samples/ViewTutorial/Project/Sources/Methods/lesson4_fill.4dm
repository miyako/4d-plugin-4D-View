//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// A table from an entity selection, with titles, formats and totals.
$area.clear()
$area.range("A1").value:="Sales"
$area.range("A1").font("Arial"; 18).bold().height(28)
var $table : cs.ViewKit.Range
$table:=$area.fill("A3"; ds.Sales.all().orderBy("region, product"); [\
	{path: "region"; title: "Region"; width: 90}; \
	{path: "product"; title: "Product"; width: 130}; \
	{path: "day"; title: "Date"; width: 90}; \
	{path: "quantity"; title: "Quantity"; align: "right"; total: "sum"}; \
	{path: "amount"; title: "Amount"; format: "###,##0.00"; align: "right"; total: "sum"}])
$area.range($table.left; $table.top; $table.right; $table.top).bold().fill("#1F6FB4").color("#FFFFFF")
$area.range($table.left; $table.bottom+1; $table.right; $table.bottom+1).bold().border("top")
return $table.address+", total "+$area.range($table.right; $table.bottom+1).text
