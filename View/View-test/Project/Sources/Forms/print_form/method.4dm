var $e : Integer
var $t : Text
If (Form event code=On Printing Detail) | (Form event code=On Load)
	Form.events:=(Form.events=Null ? "" : Form.events)+String(Form event code)+" "
	If (printArea#0) & (Form.done=Null)
		PV SET CELL TEXT VALUE(printArea; 1; 1; "Printed 日本語 text")
		PV SET CELL NUM VALUE(printArea; 2; 2; 3)
		PV SET CELL FORMULA(printArea; 2; 3; "=B2*14")
		PV SET CELL PROPERTY(printArea; 1; 1; pv style color back odd; PV RGB to color(205; 227; 255))
		PV SET BORDER STYLE(printArea; 63; pv border style 1; 0)
		PV SET RANGE BORDER(printArea; 1; 1; 3; 4)
		PV GET LAST ERROR(printArea; $e; $t)
		Form.error:=$e
		Form.done:=True
	End if 
End if 
