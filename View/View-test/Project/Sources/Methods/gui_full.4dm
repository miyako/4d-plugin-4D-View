//%attributes = {"invisible":true}
// The full window: a modal window on the same spreadsheet. A second process ends it.
var viewArea; second : Integer
var $form : Object
var $window : Integer
$form:=New object("step"; 0; "mode"; "full")
$window:=Open form window("view_form"; Plain form window; 60; 60)
DIALOG("view_form"; $form)
CLOSE WINDOW($window)
gui_result("gui_full"; $form)
