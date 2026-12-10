// Shrink the 1280-wide screen to fit the window, so nothing is cut off.
function fit(){var s=document.querySelector('.screen');var w=document.documentElement.clientWidth-48;s.style.zoom=Math.min(1,w/1280);}
addEventListener('resize',fit);fit();
