//%attributes = {}
// Runs every step on an offscreen area and prints PASS, or FAIL and what failed. Each sheet is
// saved as Output/check/<method>.xlsx. Run it in tool4d (see README.md).
var $lesson; $step; $entry : Object
var $area : cs.ViewKit.Area
var $message : Text
var $failures : Collection
var $count : Integer
var $folder : 4D.Folder
If (Data file="")
	LOG EVENT(Into system standard outputs; "FAIL: tutorial_check needs a data file (--create-data --data=…)\n"; Error message)
	return 
End if 
tutorial_seed(True)
$folder:=tutorial_output().folder("check")
$folder.create()
$failures:=[]
$area:=cs.ViewKit.Area.new()  // one area for all, as in the window
For each ($lesson; tutorial_lessons())
	For each ($step; $lesson.steps)
		$message:=""
		tutorial_reset($area)
		Try
			EXECUTE METHOD($step.method; $message; $area)
		Catch
			$failures.push({method: $step.method; errors: Last errors})
		End try
		If ($area.ok)
			$area.save($folder.file($step.method+".xlsx"))
		End if 
		If (Not($area.ok))
			$failures.push({method: $step.method; errors: $area.errors.copy()})
		End if 
		If ($message="")
			$failures.push({method: $step.method; message: "said nothing"})
		End if 
		If ($step.expect#Null)
			If (Position($step.expect; $message)=0)
				$failures.push({method: $step.method; message: $message; expected: $step.expect})
			End if 
		End if 
		LOG EVENT(Into system standard outputs; ($area.ok ? "ok   " : "FAIL ")+$step.method+": "+$message+"\n"; Information message)
		$area.clearErrors()
		$count+=1
	End for each 
End for each 
$area.close()
For each ($entry; Compile project({targets: []}).errors)
	$failures.push({method: String($entry.code.path)+":"+String($entry.lineInFile); message: $entry.message; warning: Not($entry.isError)})
End for each 
For each ($message; ["sales.xlsx"; "sales.csv"; "sales.pdf"; "sales.html"; "sales.png"; "sales.svg"; "printed.pdf"])
	If (Not(tutorial_output().file($message).exists))
		$failures.push({method: "Output"; message: $message+" was not written"})
	End if 
End for each 
LOG EVENT(Into system standard outputs; ($failures.length=0 ? "PASS: " : "FAIL: "+JSON Stringify($failures; *)+"\n")+String($count)+" steps run\n"; Information message)
