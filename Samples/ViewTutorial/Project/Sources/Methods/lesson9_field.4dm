//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
// The whole document fits in a BLOB field or an object attribute.
var $sale : cs.SalesEntity
lesson4_fill($area)
$sale:=ds.Sales.all().first()
$sale.sheet_:=$area.toBlob()
$sale.save()
$area.clear()
$area.fromBlob($sale.sheet_)
return String($sale.sheet_.size)+" bytes. A field called like the area, with an underscore, is saved with its record by itself."
