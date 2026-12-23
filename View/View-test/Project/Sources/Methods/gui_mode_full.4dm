//%attributes = {"invisible":true}
var $e : Integer
var $t : Text
Case of 
	: (Form.step=2)
		PV SET CELL NUM VALUE(viewArea; 1; 1; 1)
		Form.before:=PV Get cell num value(viewArea; 1; 1)
		$e:=New process("gui_full_helper"; 0; "helper"; Current form window; viewArea)
		SET TIMER(0)
		PV EXECUTE COMMAND(viewArea; pv cmd go to full screen)
		PV GET LAST ERROR(viewArea; $e; $t)
		Form.error:=$e
		Form.after:=PV Get cell num value(viewArea; 1; 2)
		CANCEL
End case 
