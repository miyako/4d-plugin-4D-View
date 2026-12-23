//%attributes = {"invisible":true}
#DECLARE($area : Integer; $on : Integer)
var $p : Integer
For each ($p; [pv show menu bar; pv show standard toolbar; pv show numbers toolbar; pv show style toolbar; pv show borders toolbar; pv show formula toolbar])
	PV SET AREA PROPERTY($area; $p; $on)
End for each 
