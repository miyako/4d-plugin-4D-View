var $e; $c; $r : Integer
var $t : Text
Case of 
	: (Form event code=On Load)
		SET TIMER(Bool(Form.ime) ? 40 : 12)
	: (Form event code=On Timer)
		Form.step+=1
		Case of 
			: (Form.mode#Null)
				EXECUTE METHOD("gui_mode_"+Form.mode)
			: (Form.step=1)
				Form.areas:=[viewArea; second]
				gui_bars(second; 0)
				For each ($e; [pv on clicked; pv on double clicked; pv on selection changed; pv on active cell changed; pv on cell value changed; pv on getting focus; pv on losing focus; pv on keyboard; pv on right clicked])
					PV ON EVENT(viewArea; $e; "view_on_event")
					PV ON EVENT(second; $e; "view_on_event")
				End for each 
				PV SET CELL TEXT VALUE(viewArea; 1; 1; "Budget 予算")
				PV SET CELL NUM VALUE(viewArea; 2; 2; 1234.5)
				PV SET CELL CONTROL(second; 4; 2; pv control push button; ""; "view_on_button"; "Go")
				PV GET LAST ERROR(second; $e; $t)
				Form.error1:=$e
			: (Form.step=3)
				gui_shot("gui_form_1")
				gui_click_cell("second"; second; 2; 2; False)
			: (Form.step=5)
				PV GET CURRENT CELL(second; $c; $r)
				Form.current:=[$c; $r]
				If (Not(Bool(Form.ime)))
					gui_type("12")
				End if 
			: (Form.step=11)
				gui_shot("gui_form_2")
				POST KEY(Carriage return; 0; Current process)
			: (Form.step=13)
				Form.typed:=[PV Get cell num value(second; 2; 2); PV Get cell text value(second; 2; 2)]
				PV GET CURRENT CELL(second; $c; $r)
				Form.after:=[$c; $r]
				Form.first:=PV Get cell text value(viewArea; 1; 1)  // the area with the focus when the form opens
				If (Not(Bool(Form.ime)))
					gui_type("=B2*2")
					POST KEY(Tab; 0; Current process)
				End if 
			: (Form.step=16)
				PV GET CURRENT CELL(second; $c; $r)
				Form.tabbed:=[$c; $r]
				Form.formula:=[PV Get cell formula(second; 2; 3); PV Get cell num value(second; 2; 3)]
				PV EXECUTE COMMAND(second; pv cmd edit undo)
				Form.undone:=PV Get cell value type(second; 2; 3)
				PV EXECUTE COMMAND(second; pv cmd edit redo)
				gui_click_cell("second"; second; 4; 2; False)
			: (Form.step=18)
				gui_click_cell("second"; second; 0; 3; False)  // a row header
			: (Form.step=20)
				Form.row:=PV Is row selected(second; 3)
				gui_shot("gui_form_3")
				gui_click_cell("second"; second; 2; 2; False)
			: (Form.step=22)
				POST KEY(Backspace; 0; Current process)
			: (Form.step=24)
				Form.deleted:=PV Get cell value type(second; 2; 2)
				PV GET LAST ERROR(second; $e; $t)
				Form.error2:=$e
				CANCEL
		End case 
End case 
