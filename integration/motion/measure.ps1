param([string[]]$Names=@('before','final'))
Add-Type -AssemblyName System.Drawing
$base=Join-Path $PSScriptRoot '../../results/motion'
foreach($name in $Names){
$dir=Join-Path $base $name
$ref=[System.Drawing.Bitmap]::new((Join-Path $dir 'front.png'))
try {
foreach($frame in @('front','right','left','return-right','return-left','return','frozen-side','frozen-front')){
 $im=[System.Drawing.Bitmap]::new((Join-Path $dir ($frame+'.png')))
 $sum=0.0;$black=0;$errorTotal=0.0;$glassError=0.0;$glassN=0
 try{
 for($y=0;$y -lt $im.Height;++$y){for($x=0;$x -lt $im.Width;++$x){
 $a=$im.GetPixel($x,$y);$b=$ref.GetPixel($x,$y)
 $sum+=($a.R+$a.G+$a.B)/3.0
 if(($a.R -lt 24) -and ($a.G -lt 24) -and ($a.B -lt 24)){++$black}
 $e=([Math]::Abs([int]$a.R-$b.R)+[Math]::Abs([int]$a.G-$b.G)+[Math]::Abs([int]$a.B-$b.B))/3.0
 $errorTotal+=$e
 if(($x-215)*($x-215)+($y-184)*($y-184) -le 33*33){$glassError+=$e;++$glassN}
 }}
 $n=$im.Width*$im.Height
 $same=$frame -in @('front','return-right','return-left','return','frozen-front')
 [pscustomobject]@{revision=$name;view=$frame;darkPercent=[Math]::Round($black*100.0/$n,2);mean=[Math]::Round($sum/$n,2);returnMAE=if($same){[Math]::Round($errorTotal/$n,2)};glassMAE=if($same){[Math]::Round($glassError/$glassN,2)}}
 }finally{$im.Dispose()}
}
}finally{$ref.Dispose()}
}
