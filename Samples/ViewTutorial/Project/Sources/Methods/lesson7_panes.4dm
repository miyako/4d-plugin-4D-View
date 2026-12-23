//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
lesson4_fill($area)
PV ADD HOR SPLITTER($area.ref; 1; 90; 1)  // locked: the user cannot move it
PV SET HOR PANE PROPERTY($area.ref; 1; pv pane lock scrollbar; pv value on)
return String(PV Get area property($area.ref; pv hor pane count))+" panes: the titles stay when the rows below scroll."
