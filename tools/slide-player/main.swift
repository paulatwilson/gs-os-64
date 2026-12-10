import AppKit
import UniformTypeIdentifiers
import WebKit

@MainActor
final class SlidePlayer: NSObject, NSApplicationDelegate, WKNavigationDelegate {
    private var window: NSWindow!
    private var webView: WKWebView!
    private var deck: URL?
    private var showsControls = false
    private let controlsSelector = "nav.controls[aria-label='Slide controls'], [data-slide-player-controls]"

    func applicationDidFinishLaunching(_ notification: Notification) {
        let size = NSSize(width: 960, height: 540)
        window = NSWindow(contentRect: NSRect(origin: .zero, size: size),
                          styleMask: [.titled, .closable, .miniaturizable, .resizable, .fullSizeContentView],
                          backing: .buffered, defer: false)
        window.title = "Slide Player"
        window.titleVisibility = .hidden
        window.titlebarAppearsTransparent = true
        for button in [NSWindow.ButtonType.closeButton, .miniaturizeButton, .zoomButton] {
            window.standardWindowButton(button)?.isHidden = true
        }
        window.backgroundColor = .black
        window.contentAspectRatio = size
        window.contentMinSize = NSSize(width: 320, height: 180)
        window.collectionBehavior = .fullScreenPrimary
        window.isReleasedWhenClosed = false
        window.center()

        webView = WKWebView(frame: .zero)
        webView.navigationDelegate = self
        window.contentView = webView
        installMenus()
        showWindow()
        if let deck {
            load(deck)
        } else if let previous = UserDefaults.standard.url(forKey: "lastDeck"),
                  !previous.isFileURL || FileManager.default.isReadableFile(atPath: previous.path) {
            load(previous)
        } else {
            webView.loadHTMLString("""
                <!doctype html><meta name="viewport" content="width=device-width">
                <style>
                body { margin:0; min-height:100vh; display:grid; place-items:center;
                    background:#101117; color:#f5f5f7; font:18px -apple-system,sans-serif; }
                p { text-align:center; } kbd { color:#b7b9c5; }
                </style><p>Open a slideshow <kbd>⌘O</kbd></p>
                """, baseURL: nil)
        }
    }

    func application(_ application: NSApplication, open urls: [URL]) {
        guard let url = urls.first else { return }
        if webView == nil { deck = url } else { load(url) }
    }

    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows: Bool) -> Bool {
        if !hasVisibleWindows { showWindow() }
        return true
    }

    private func showWindow() {
        window.makeKeyAndOrderFront(nil)
        window.makeFirstResponder(webView)
        NSApp.activate(ignoringOtherApps: true)
    }

    private func load(_ url: URL) {
        deck = url
        showWindow()
        if url.isFileURL {
            webView.loadFileURL(url, allowingReadAccessTo: assetFolder(for: url))
        } else {
            webView.load(URLRequest(url: url))
        }
    }

    // A deck in a checkout can refer to assets in sibling folders.
    private func assetFolder(for url: URL) -> URL {
        let folder = url.deletingLastPathComponent()
        var ancestor = folder
        while ancestor.path != "/" {
            if FileManager.default.fileExists(atPath: ancestor.appendingPathComponent(".git").path) {
                return ancestor
            }
            ancestor.deleteLastPathComponent()
        }
        return folder
    }

    @objc private func openDeck() {
        let picker = NSOpenPanel()
        picker.allowedContentTypes = [.html]
        picker.allowsMultipleSelection = false
        if picker.runModal() == .OK, let url = picker.url { load(url) }
    }

    @objc private func openAddress() {
        let alert = NSAlert()
        alert.messageText = "Open Slideshow URL"
        alert.addButton(withTitle: "Open")
        alert.addButton(withTitle: "Cancel")
        let field = NSTextField(frame: NSRect(x: 0, y: 0, width: 360, height: 24))
        field.placeholderString = "https://"
        alert.accessoryView = field
        alert.window.initialFirstResponder = field
        guard alert.runModal() == .alertFirstButtonReturn else { return }
        let value = field.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)
        guard let url = URL(string: value), let scheme = url.scheme?.lowercased(),
              ["http", "https"].contains(scheme), let host = url.host, !host.isEmpty else {
            showError("Enter an HTTP or HTTPS slideshow URL.")
            return
        }
        load(url)
    }

    @objc private func reloadDeck() {
        webView.reload()
    }

    @objc private func fullScreen() {
        showWindow()
        window.toggleFullScreen(nil)
    }

    @objc private func toggleControls(_ item: NSMenuItem) {
        showsControls.toggle()
        item.state = showsControls ? .on : .off
        updateControls()
    }

    private func updateControls() {
        let css = showsControls ? "" : "\(controlsSelector) { display: none !important; }"
        webView.evaluateJavaScript("""
            (() => {
                const id = 'slide-player-controls-style';
                let style = document.getElementById(id);
                if (!style) {
                    style = document.createElement('style');
                    style.id = id;
                    document.head.appendChild(style);
                }
                style.textContent = `\(css)`;
            })()
            """)
    }

    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) {
        if let deck { UserDefaults.standard.set(deck, forKey: "lastDeck") }
        updateControls()
        window.makeFirstResponder(webView)
    }

    func webView(_ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!,
                 withError error: Error) {
        guard (error as NSError).code != NSURLErrorCancelled else { return }
        showError(error.localizedDescription)
    }

    private func showError(_ message: String) {
        let alert = NSAlert()
        alert.messageText = "Couldn’t open the slideshow"
        alert.informativeText = message
        alert.beginSheetModal(for: window)
    }

    private func installMenus() {
        let bar = NSMenu()
        func menu(_ title: String) -> NSMenu {
            let item = NSMenuItem()
            let submenu = NSMenu(title: title)
            item.submenu = submenu
            bar.addItem(item)
            return submenu
        }
        func action(_ menu: NSMenu, _ title: String, _ selector: Selector,
                    _ key: String, _ modifiers: NSEvent.ModifierFlags = [.command]) {
            let item = menu.addItem(withTitle: title, action: selector, keyEquivalent: key)
            item.target = self
            item.keyEquivalentModifierMask = modifiers
        }
        menu("Slide Player").addItem(withTitle: "Quit Slide Player",
                                    action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        let file = menu("File")
        action(file, "Open Slideshow…", #selector(openDeck), "o")
        action(file, "Open Slideshow URL…", #selector(openAddress), "o", [.command, .shift])
        file.addItem(withTitle: "Close Window", action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w")
        let view = menu("View")
        action(view, "Reload Slideshow", #selector(reloadDeck), "r")
        action(view, "Show Slide Navigation", #selector(toggleControls(_:)), "n", [.command, .shift])
        action(view, "Toggle Full Screen", #selector(fullScreen), "f", [.command, .control])
        NSApp.mainMenu = bar
    }
}

MainActor.assumeIsolated {
    let app = NSApplication.shared
    let player = SlidePlayer()
    app.setActivationPolicy(.regular)
    app.delegate = player
    withExtendedLifetime(player) { app.run() }
}
