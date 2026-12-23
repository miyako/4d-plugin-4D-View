//%attributes = {"invisible":true}
// Compiles the project; then run test_all with --compiled.
var $status; $e : Object
$status:=Compile project
For each ($e; $status.errors)
	LOG EVENT(Into system standard outputs; ($e.isError ? "FAIL " : "warning ")+$e.message+" "+JSON Stringify($e.code)+" line "+String($e.line)+"\n")
End for each 
LOG EVENT(Into system standard outputs; ($status.success ? "PASS\n" : "FAIL\n"))
