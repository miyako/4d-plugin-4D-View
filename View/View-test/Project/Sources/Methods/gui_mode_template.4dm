//%attributes = {"invisible":true}
var $e : Integer
var $t : Text
Case of 
	: (Form.step=2)
		Form.loaded:=[PV Get cell text value(viewArea; 1; 1); PV Get cell text value(second; 1; 1)]
		PV SET CELL TEXT VALUE(viewArea; 1; 2; "Added")
		PV EXECUTE COMMAND(viewArea; pv cmd file save template)
		PV GET LAST ERROR(viewArea; $e; $t)
		Form.error:=$e
		CANCEL
End case 
