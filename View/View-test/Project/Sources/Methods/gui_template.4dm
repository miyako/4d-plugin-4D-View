//%attributes = {"invisible":true}
// A template beside the database starts an area's document, and Save As Template writes it.
var viewArea; second : Integer
var $form : Object
var $window; $area : Integer
var $file : 4D.File
$file:=Folder(fk database folder).file("viewArea_.xlsx")
$area:=PV New offscreen area
PV SET CELL TEXT VALUE($area; 1; 1; "From the template")
PV SAVE DOCUMENT($area; File($file.path).platformPath; 0; 1; pv view)
PV DELETE OFFSCREEN AREA($area)
$form:=New object("step"; 0; "mode"; "template"; "written"; $file.exists)
$window:=Open form window("view_form"; Plain form window; 60; 60)
DIALOG("view_form"; $form)
CLOSE WINDOW($window)
$area:=PV New offscreen area
PV OPEN DOCUMENT($area; File($file.path).platformPath; 0)
$form.saved:=PV Get cell text value($area; 1; 2)
PV DELETE OFFSCREEN AREA($area)
$file.delete()
gui_result("gui_template"; $form)
