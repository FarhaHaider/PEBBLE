// Look and buttons of the phone settings page (used by the wifi_settings tab).
// It lives here because the Arduino IDE gets confused by JavaScript inside a tab.
#pragma once

const char SETTINGS_STYLE[] PROGMEM = R"HTML(<style>
h2{font-size:15px;color:#78cdff;margin:26px 0 6px}
label{display:flex;justify-content:space-between;align-items:center;gap:12px;padding:10px 0;border-bottom:1px solid #1d2340;font-size:16px}
label input[type=number]{width:76px;margin:0;padding:9px;text-align:right}
label input[type=time]{width:auto;margin:0;padding:9px;color-scheme:dark}
label input[type=range]{width:150px;padding:0;margin:0;accent-color:#78cdff}
label input[type=checkbox]{width:24px;height:24px;margin:0;accent-color:#78cdff}
select{padding:9px;border-radius:12px;border:1px solid #2a3050;background:#151a30;color:#fff;font-size:16px}
textarea{width:100%;box-sizing:border-box;height:150px;padding:12px;border-radius:12px;border:1px solid #2a3050;background:#151a30;color:#fff;font:16px/1.5 inherit}
button.alt{width:100%;padding:12px;margin-top:10px;border:1px solid #2a3050;border-radius:12px;background:none;color:#aab;font-size:15px}
button.bad{color:#ff8a9c}
#msg{min-height:22px;text-align:center;margin:12px 0;color:#7de0a0}
#msg.err{color:#ff8a9c}
</style>)HTML";

const char SETTINGS_SCRIPT[] PROGMEM = R"HTML(<script>
var f=document.getElementById('f'),m=document.getElementById('msg');
function say(t,e){m.textContent=t;m.className=e?'err':''}
function send(u,b){return fetch(u,{method:'POST',body:b}).then(function(r){return r.text().then(function(t){if(!r.ok)throw t;return t})})
 .catch(function(e){say(typeof e=='string'?e:"Can't reach Pebble. Hold it for 3 seconds to open settings again.",1);throw e})}
f.onsubmit=function(e){e.preventDefault();
 var q=f.quotes.value.split('\n').filter(function(l){return l.trim()});
 var l=q.find(function(x){return x.trim().length>45});
 if(l){say('This quote is too long (45 characters at most): '+l,1);return}
 if(q.length>20){say('Pebble can keep 20 quotes. You have '+q.length+'.',1);return}
 send('/settings',new URLSearchParams(new FormData(f))).then(function(){say('Saved!')},function(){})};
function bye(t){f.style.display='none';document.getElementById('more').style.display='none';say(t)}
function done(){send('/done').then(function(){bye('All done! You can close this page.')},function(){})}
function reset(){if(confirm('Go back to the standard settings? Your own quotes stay.'))send('/reset').then(function(){location.reload()},function(){})}
function forget(){if(confirm('Forget this WiFi? Pebble will ask you to set it up again.'))send('/forget').then(function(){bye('WiFi forgotten. Look at Pebble to set it up again.')},function(){})}
</script>)HTML";
