//%attributes = {"invisible":true}
// The area "sheet" keeps its document in the field sheet_ of the form's table.
var sheet : Integer
var record : Object
record:=New object("adding"; True; "values"; New collection)
FORM SET INPUT([Budgets]; "input")
ADD RECORD([Budgets]; *)
record.records:=Records in table([Budgets])
ADD RECORD([Budgets]; *)
record.adding:=False
ALL RECORDS([Budgets])
ORDER BY([Budgets]; [Budgets]ID; >)
MODIFY RECORD([Budgets]; *)
record.size:=BLOB size([Budgets]sheet_)
gui_result("gui_record"; record)
