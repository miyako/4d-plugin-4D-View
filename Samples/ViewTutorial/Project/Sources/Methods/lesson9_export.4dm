//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
var $name : Text
lesson4_fill($area)
For each ($name; ["sales.csv"; "sales.pdf"; "sales.html"; "sales.png"; "sales.svg"])
	$area.save(tutorial_output().file($name))
End for each 
return "CSV, PDF, HTML, PNG and SVG are in the Output folder."
