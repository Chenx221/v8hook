(function () {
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

    function sendToTextractorBridge(text, type) {
        try {
            const payload = JSON.stringify({
                text: String(text),
                type: type
            });

            if (typeof window.sendToTextractor === 'function') {
                window.sendToTextractor(payload);
            } else if (typeof sendToTextractor === 'function') {
                sendToTextractor(payload);
            }
        } catch (e) {
            safeError('Failed to call native binding:', e);
        }
    }

    var checkCount = 0;
    var checkInterval = setInterval(function () {
        checkCount++;

        if (typeof Game_Interpreter !== 'undefined' && Game_Interpreter.prototype) {
            clearInterval(checkInterval);

            if (Game_Interpreter.prototype._textractorHooked) {
                safeLog('Game_Interpreter already hooked.');
                return;
            }
            Game_Interpreter.prototype._textractorHooked = true;

            var _orig101 = Game_Interpreter.prototype.command101;
            Game_Interpreter.prototype.command101 = function () {
                var result = _orig101.apply(this, arguments);
                try {
                    if (typeof $gameMessage !== 'undefined' && $gameMessage && typeof $gameMessage._texts !== 'undefined') {
                        var texts = $gameMessage._texts;
                        if (Array.isArray(texts) && texts.length > 0) {
                            var fullText = texts.join('\n');
                            if ($gameMessage._speakerName != 'undefined' && $gameMessage._speakerName.trim().length > 0) {
                                fullText = "[" + $gameMessage._speakerName.trim() + "] " + fullText;
                            }
                            if (typeof $gameVariables !== 'undefined' && $gameVariables && $gameVariables._data) {
                                fullText = fullText.replace(/\\[vV]\[(\d+)\]/g, function (match, varId) {
                                    var id = parseInt(varId, 10);
                                    var val = $gameVariables._data[id];
                                    return (val !== undefined && val !== null) ? val : 0;
                                });
                            }
                            fullText = fullText.replace(/\\[cC]\[\d+\]|\\\.|\\SE\[[^\]]*\]|\\[!\^\|<>]/g, '');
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

            window.__textractorBridgeInstalled = true;
            safeLog('Bridge for RPG Maker MZ installed successfully!');
        }

        if (checkCount > 240) {
            clearInterval(checkInterval);
            safeLog('Hook timeout. Game_Interpreter not found on this target.');
        }
    }, 500);
})();