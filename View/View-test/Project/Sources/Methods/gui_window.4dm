//%attributes = {"invisible":true}
// 4D 21 no longer has Open external window; cs.ViewKit.Window takes its place. The form
// only keeps the process's events running.
var viewArea; second : Integer
var viewEvents : Collection
var $form : Object
var $window : Integer
viewEvents:=New collection
$form:=New object("step"; 0; "mode"; "window")
$window:=Open form window("view_form"; Plain form window; 40; 40)
DIALOG("view_form"; $form)
CLOSE WINDOW($window)
OB REMOVE($form; "sheet")
$form.events:=viewEvents
gui_result("gui_window"; $form)
