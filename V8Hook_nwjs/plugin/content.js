// content.js
const WS_PORT = 8960;
const WS_URL = `ws://127.0.0.1:${WS_PORT}`;
let socket = null;
let isSocketReady = false;

function connect() {
    socket = new WebSocket(WS_URL);
    socket.onopen = () => { console.log('[TextractorBridge] WebSocket Connected!'); isSocketReady = true; };
    socket.onclose = () => { isSocketReady = false; setTimeout(connect, 3000); };
}
connect();

window.addEventListener('message', (event) => {
    if (event.source !== window || !event.data || !event.data._tb) return;
    if (isSocketReady && socket.readyState === WebSocket.OPEN) {
        socket.send(JSON.stringify({
            text: String(event.data.text),
            type: event.data.type,
            timestamp: Date.now()
        }));
    }
});

const hookCode = `
(function() {
    function tbSend(text, type) {
        window.postMessage({ _tb: true, text: text, type: type }, '*');
    }

    function safeLog(msg) {
        if (typeof console !== 'undefined' && console && typeof console.log === 'function') {
            console.log('[Textractor Bridge] ' + msg);
        }
    }
    function safeError(msg, err) {
        if (typeof console !== 'undefined' && console && typeof console.error === 'function') {
            console.error('[Textractor Bridge] ' + msg, err);
        }
    }

    safeLog('Script injected into document context, preparing tracker...');

    if (window.__textractorBridgeInstalled) {
        safeLog('Bridge already active on this window.');
        return;
    }
    window.__textractorBridgeInstalled = true;

    function sendToTextractorBridge(text, type) {
        try {
            tbSend(text, type);
        } catch (e) {
            safeError('Failed to send via tbSend:', e);
        }
    }

    let glinkTexts = [];
    let glinkDebounceTimer = null;

    function flushGlinkTexts() {
        if (glinkTexts.length === 0) return;
        const combined = glinkTexts.join('\\n');
        sendToTextractorBridge(combined, 0x2);
        glinkTexts = [];
        glinkDebounceTimer = null;
    }

    function collectGlinkText(text) {
        if (!text) return;
        glinkTexts.push(String(text).trim());
        if (glinkDebounceTimer !== null) {
            clearTimeout(glinkDebounceTimer);
        }
        glinkDebounceTimer = setTimeout(flushGlinkTexts, 150);
    }

    var checkCount = 0;
    var checkInterval = setInterval(function () {
        checkCount++;

        // ==================== 1. RPG Maker MV/MZ ====================
        if (typeof Game_Interpreter !== 'undefined' && Game_Interpreter.prototype) {
            if (!Game_Interpreter.prototype._textractorHooked) {
                Game_Interpreter.prototype._textractorHooked = true;

                var _orig101 = Game_Interpreter.prototype.command101;
                Game_Interpreter.prototype.command101 = function () {
                    var result = _orig101.apply(this, arguments);
                    try {
                        if (typeof $gameMessage !== 'undefined' && $gameMessage && typeof $gameMessage._texts !== 'undefined') {
                            var texts = $gameMessage._texts;
                            if (Array.isArray(texts) && texts.length > 0) {
                                var fullText = texts.join('\\n');
                                if ($gameMessage && typeof $gameMessage._speakerName === 'string' && $gameMessage._speakerName.trim().length > 0) {
                                    if ($gameMessage._speakerName !== 'undefined') {
                                        fullText = "[" + $gameMessage._speakerName.trim() + "] " + fullText;
                                    }
                                }

                                let lastText = "";
                                let loopCount = 0;
                                const maxLoops = 5;

                                while (fullText !== lastText && loopCount < maxLoops) {
                                    lastText = fullText;
                                    loopCount++;

                                    if (typeof $dataI18nTexts !== 'undefined' && $dataI18nTexts &&
                                        typeof ConfigManager !== 'undefined' && ConfigManager &&
                                        typeof ConfigManager.language === 'function') {
                                        
                                        var currentLang = ConfigManager.language();
                                        fullText = fullText.replace(/\\\\I18N\\[(\\d+)\\]/gi, function (match, i18nId) {
                                            var obj = $dataI18nTexts[parseInt(i18nId, 10)];
                                            return (obj && typeof obj[currentLang] === 'string') ? obj[currentLang] : match;
                                        });
                                    }

                                    if (typeof $gameActors !== 'undefined' && $gameActors) {
                                        fullText = fullText.replace(/\\\\[nN]\\[(\\d+)\\]/g, function (match, actorId) {
                                            var id = parseInt(actorId, 10);
                                            var actor = $gameActors.actor(id);
                                            if (actor) {
                                                var nameStr = (typeof actor.name === 'function') ? actor.name() : actor._name;
                                                return (typeof nameStr === 'string') ? nameStr : match;
                                            }
                                            return match;
                                        });
                                    }

                                    if (typeof $gameVariables !== 'undefined' && $gameVariables) {
                                        fullText = fullText.replace(/\\\\[vV]\\[(\\d+)\\]/g, function (match, varId) {
                                            var id = parseInt(varId, 10);
                                            var val = $gameVariables.value(id); 
                                            return (val !== undefined && val !== null) ? val : 0;
                                        });
                                    }
                                }

                                fullText = fullText.replace(/\\\\[cC]\\[\\d+\\]|\\\\\\.|\\\\SE\\[[^\\]]*\\]|\\\\[!\\^\\|<>]/g, '');
                                fullText = fullText.replace(/\\\\\\\\n/g, '\\n').replace(/\\\\n/g, '\\n');
                                if (fullText.trim().length > 0) {
                                    sendToTextractorBridge(fullText, 0x1);
                                }
                            }
                        }
                    } catch (e) {
                        safeError('Error during processing command101:', e);
                    }
                    return result;
                };

                safeLog('Bridge for RPG Maker installed successfully!');
                clearInterval(checkInterval);
                return;
            }
        }

        // ==================== 2. Tyrano ====================
        if (typeof tyrano !== 'undefined' && tyrano.plugin && tyrano.plugin.kag && tyrano.plugin.kag.tag && tyrano.plugin.kag.tag.text) {
            var textTag = tyrano.plugin.kag.tag.text;

            if (!textTag._textractorHooked) {
                textTag._textractorHooked = true;

                var text_sentence = "";
                var needCombine = false;

                var _origShowMessage = textTag.showMessage;
                textTag.showMessage = function (message_str, pm, isVertical) {
                    try {
                        pm = pm || {};
                        var textVal = pm.val !== undefined ? String(pm.val) : String(message_str);

                        if (needCombine) {
                            text_sentence += textVal;
                        } else {
                            text_sentence = textVal;
                        }

                        var shouldCombineNext = false;
                        if (this.kag && this.kag.ftag && Array.isArray(this.kag.ftag.array_tag)) {
                            var nextIdx = this.kag.ftag.current_order_index + 1;
                            if (nextIdx < this.kag.ftag.array_tag.length && this.kag.ftag.array_tag[nextIdx]) {
                                var checkName = this.kag.ftag.array_tag[nextIdx].name;
                                var nextcheckName = this.kag.ftag.array_tag[nextIdx+1] ? this.kag.ftag.array_tag[nextIdx+1].name : '';
                                if (
                                    checkName === "text" ||
                                    checkName === "wait" ||
                                    checkName === "r" ||
                                    checkName === "Hxn" ||
                                    checkName === "endmacro" ||
                                    checkName === "ruby" ||
                                    checkName === "glink" ||
                                    checkName === "resetdelay" ||
                                    checkName === "delay"
                                ) {
                                    shouldCombineNext = true;
                                }
                                if(nextcheckName === "_tb_end_text") {
                                    shouldCombineNext = false;
                                }
                            }
                        }

                        needCombine = shouldCombineNext;

                        if (!needCombine) {
                            var finalOutput = text_sentence;

                            var chara_name = "";
                            if (this.kag.stat && this.kag.stat.chara_ptext && typeof $ !== 'undefined') {
                                var nameEl = $("." + this.kag.stat.chara_ptext);
                                if (nameEl.length > 0) {
                                    var rawHtml = nameEl.html();
                                    if (rawHtml && rawHtml.trim() !== "" && rawHtml !== "null" && rawHtml !== "undefined") {
                                        chara_name = nameEl.text().trim();
                                    }
                                }
                            }

                            if (chara_name !== "") {
                                finalOutput = "[" + chara_name + "] " + finalOutput;
                            }

                            finalOutput = finalOutput.replace(/\\[[a-zA-Z_]+[^\\]]*\\]/g, '').trim();

                            if (finalOutput.length > 0) {
                                sendToTextractorBridge(finalOutput, 0x2);
                            }
                        }
                    } catch (e) {
                        safeError('Error during processing Tyrano smart showMessage:', e);
                    }
                    var result = _origShowMessage.apply(this, arguments);
                    return result;
                };

                var glinkTag = tyrano.plugin.kag.tag.glink;
                if (glinkTag && !glinkTag._textractorHooked) {
                    glinkTag._textractorHooked = true;
                    var _origGlinkStart = glinkTag.start;
                    glinkTag.start = function(pm) {
                        if (pm && typeof pm.text === 'string' && pm.text.trim().length > 0) {
                            collectGlinkText(pm.text);
                        }
                        return _origGlinkStart.apply(this, arguments);
                    };
                    safeLog('Glink hook installed with debounced collection.');
                }

                safeLog('Bridge for TyranoScript (Smart Look-ahead + Glink) installed successfully!');
                clearInterval(checkInterval);
                return;
            }
        }

        // ==================== 3. Visual Novel Maker (VNM) ====================
        if (typeof gs !== 'undefined' && gs.Component_TextRenderer && gs.Component_TextRenderer.prototype) {
            if (!gs.Component_TextRenderer.prototype._textractorHooked) {
                gs.Component_TextRenderer.prototype._textractorHooked = true;

                var _origCalculateLines = gs.Component_TextRenderer.prototype.calculateLines;
                gs.Component_TextRenderer.prototype.calculateLines = function(message, wordWrap, firstLineWidth) {
                    try {
                        if (message && typeof message === 'string' && message.trim().length > 0) {
                            var self = this;
                            
                            var processedText = message.replace(/\\{([A-Za-z]+):([^\\{\\}]+)\\}/gm, function(match, code, value) {
                                switch (code) {
                                    case "GN": case "GT": case "GS": case "GL":
                                    case "PN": case "PT": case "PS": case "PL":
                                    case "LN": case "LT": case "LS": case "LL":
                                    case "N":
                                        try {
                                            var tokenObj = self.createToken(code, value);
                                            
                                            if (typeof tokenObj === 'string' || typeof tokenObj === 'number') {
                                                return String(tokenObj);
                                            } 
                                            if (tokenObj && Array.isArray(tokenObj)) {
                                                return tokenObj.filter(function(item) { return typeof item === 'string'; }).join('');
                                            }
                                            if (tokenObj && typeof tokenObj === 'object' && tokenObj.code != null) {
                                                return '';
                                            }
                                        } catch (err) {
                                            safeError('Failed to parse variable token {' + code + ':' + value + '}', err);
                                        }
                                        return match;

                                    case "SZ": case "Y": case "C": case "RT": case "M":
                                        return ''; 

                                    default:
                                        return '';
                                }
                            });

                            processedText = processedText.trim();

                            if (processedText.length > 0) {
                                sendToTextractorBridge(processedText, 0x3);
                            }
                        }
                    } catch (e) {
                        safeError('Error inside VNM calculateLines hook:', e);
                    }

                    return _origCalculateLines.apply(this, arguments);
                };

                safeLog('Bridge for Visual Novel Maker installed successfully!');
                clearInterval(checkInterval);
                return;
            }
        }

        if (checkCount > 240) {
            clearInterval(checkInterval);
            safeLog('Hook timeout. No supported game engine found on this target.');
        }
    }, 500);
})();
`;

const s = document.createElement('script');
s.textContent = hookCode;
(document.head || document.documentElement).appendChild(s);
s.remove();