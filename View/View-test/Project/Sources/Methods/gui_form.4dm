//%attributes = {"invisible":true}
// Editing in a form: clicks, typing, a formula, undo, two areas, events, a button in a cell. With PV_IME_TEST=1
// the text comes from real key events and an input method composition instead.
var viewArea; second : Integer
var imeTest : Boolean
var viewEvents : Collection
var $form : Object
var $window : Integer
viewEvents:=New collection
$form:=New object("step"; 0; "note"; ""; "ime"; Bool(imeTest))
$window:=Open form window("view_form"; Plain form window; 60; 60)
DIALOG("view_form"; $form)
CLOSE WINDOW($window)
$form.events:=viewEvents
gui_result(imeTest ? "gui_ime" : "gui_form"; $form)
