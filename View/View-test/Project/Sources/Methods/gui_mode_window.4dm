//%attributes = {"invisible":true}
var $w : cs.ViewKit.Window
var $l; $t; $r; $b; $c : Integer
Case of 
	: (Form.step=1)
		$w:=cs.ViewKit.Window.new({title: "Plan"; left: 300; top: 200; width: 800; height: 500})
		Form.sheet:=$w
		Form.ref:=$w.area.ref
		$w.area.range("A1:C1").values:=[["Item"; "Quantity"; "Price"]]
		$w.area.range("A1:C1").bold().fill("#CDE3FF")
		PV ON EVENT($w.area.ref; pv on clicked; "view_on_event")
		gui_bars($w.area.ref; 0)
		Form.errors:=$w.area.errors
	: (Form.step=4)
		Form.title:=Get window title(Form.sheet.window)
		PV SET WINDOW TITLE(Form.ref; "Plan 2")
		Form.title2:=[Get window title(Form.sheet.window); PV Get window title(Form.ref)]
		GET WINDOW RECT($l; $t; $r; $b; Form.sheet.window)
		Form.rect:=[$l; $t; $r; $b]
		$l+=40+108+50  // the middle of cell B2
		$t+=20+19+9
		CONVERT COORDINATES($l; $t; XY Main window; XY Screen)  // not the same on Windows
		Form.click:=[$l; $t]
		POST CLICK($l; $t; Current process; *)
	: (Form.step=7)
		PV GET CURRENT CELL(Form.ref; $c; $r)
		Form.current:=[$c; $r]
		CALL FORM(Form.sheet.window; "gui_shot"; "gui_window_1")
	: (Form.step=9)
		Form.sheet.close()
	: (Form.step=12)
		CANCEL
End case 
