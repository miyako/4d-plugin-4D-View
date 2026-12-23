//%attributes = {}
// File > Save in lesson 8.
#DECLARE($area : Integer; $command : Integer)
var $sale : cs.SalesEntity
$sale:=ds.Sales.all().first()
$sale.sheet_:=4D.Blob.new(PV Area to blob($area))
$sale.save()
PV SET DOCUMENT PROPERTY($area; pv document modified; 0)
