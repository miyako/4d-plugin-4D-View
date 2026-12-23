//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
lesson4_fill($area)
$area.print({landscape: True; margins: 36; repeatRows: 3; grid: True; file: tutorial_output().file("printed.pdf")})
return "Output/printed.pdf: the first three rows are repeated on each page. Without file, it goes to the printer."
