//%attributes = {"invisible":true}
#DECLARE($area : Integer)
gui_shot("gui_full_1")
PV SET CELL NUM VALUE($area; 1; 2; 2)
PV EXECUTE COMMAND($area; pv cmd go to full screen)  // back to the form
