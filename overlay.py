#!/usr/bin/env python3
"""
Desktop overlay notification that displays Gemini AI responses
on top of the screen with proper rich text formatting.
Reads text from stdin or command-line argument.
"""

import tkinter as tk
import tkinter.font as tkfont
import sys
import re

# ── Config ──────────────────────────────────────────────
BG_COLOR       = "#1a1a2e"
TEXT_COLOR     = "#e8e8e8"
BOLD_COLOR     = "#ffffff"
ACCENT_COLOR   = "#00d4ff"
BULLET_COLOR   = "#00d4ff"
CLOSE_COLOR    = "#ff5555"
FONT_FAMILY    = "Ubuntu"
FONT_SIZE      = 13
HEADER_SIZE    = 14
PADDING        = 20
OPACITY        = 0.94
POSITION       = "top-right"
MARGIN         = 15
MAX_HEIGHT_PCT = 0.85
MAX_WIDTH_PX   = 560
# ────────────────────────────────────────────────────────


def get_text():
    if len(sys.argv) > 1:
        return " ".join(sys.argv[1:])
    if not sys.stdin.isatty():
        return sys.stdin.read().strip()
    return "No text provided."


def insert_rich_text(text_widget, raw_text):
    """Parse markdown-style text and insert with proper bold/italic tags."""

    lines = raw_text.strip().split('\n')
    first_line = True

    for line in lines:
        stripped = line.strip()

        # Blank line → paragraph gap
        if not stripped:
            text_widget.insert(tk.END, "\n\n")
            first_line = True
            continue

        if not first_line:
            text_widget.insert(tk.END, "\n")
        first_line = False

        # Detect bullet / numbered list lines
        bullet_prefix = ""
        content = stripped
        list_match = re.match(r'^(\d+[\.\)]\s+|[-*•]\s+)', stripped)
        if list_match:
            bullet_prefix = "  " + list_match.group(0).replace('*', '•').replace('-', '•')
            content = stripped[list_match.end():]
            text_widget.insert(tk.END, bullet_prefix, "bullet")

        # Parse inline markdown: **bold**, *italic*, ***bold-italic***
        pattern = r'(\*\*\*(.+?)\*\*\*|\*\*(.+?)\*\*|\*(.+?)\*)'
        last_end = 0

        for m in re.finditer(pattern, content):
            # Insert plain text before this match
            if m.start() > last_end:
                text_widget.insert(tk.END, content[last_end:m.start()], "normal")

            if m.group(2):      # ***bold-italic***
                text_widget.insert(tk.END, m.group(2), "bold_italic")
            elif m.group(3):    # **bold**
                text_widget.insert(tk.END, m.group(3), "bold")
            elif m.group(4):    # *italic*
                text_widget.insert(tk.END, m.group(4), "italic")

            last_end = m.end()

        # Insert remaining plain text after last match
        if last_end < len(content):
            text_widget.insert(tk.END, content[last_end:], "normal")


def create_overlay(text):
    root = tk.Tk()
    root.title("Gemini AI")
    root.overrideredirect(True)
    root.attributes("-topmost", True)
    root.configure(bg=BG_COLOR)

    try:
        root.attributes("-alpha", OPACITY)
    except tk.TclError:
        pass

    # ── Main frame ──
    frame = tk.Frame(root, bg=BG_COLOR, padx=PADDING, pady=PADDING)
    frame.pack(fill=tk.BOTH, expand=True)

    # ── Header bar ──
    header_frame = tk.Frame(frame, bg=BG_COLOR)
    header_frame.pack(fill=tk.X, pady=(0, 10))

    title_label = tk.Label(
        header_frame,
        text="✦ Gemini AI",
        font=(FONT_FAMILY, HEADER_SIZE, "bold"),
        fg=ACCENT_COLOR,
        bg=BG_COLOR,
        anchor="w"
    )
    title_label.pack(side=tk.LEFT)

    close_btn = tk.Label(
        header_frame,
        text=" ✕ ",
        font=(FONT_FAMILY, HEADER_SIZE, "bold"),
        fg=CLOSE_COLOR,
        bg=BG_COLOR,
        cursor="hand2"
    )
    close_btn.pack(side=tk.RIGHT)
    close_btn.bind("<Button-1>", lambda e: root.destroy())

    # ── Separator ──
    sep = tk.Frame(frame, bg=ACCENT_COLOR, height=1)
    sep.pack(fill=tk.X, pady=(0, 10))

    # ── Rich Text Area ──
    screen_h = root.winfo_screenheight()
    screen_w = root.winfo_screenwidth()
    max_text_h = int(screen_h * MAX_HEIGHT_PCT)

    text_frame = tk.Frame(frame, bg=BG_COLOR)
    text_frame.pack(fill=tk.BOTH, expand=True)

    # Fonts
    font_normal      = tkfont.Font(family=FONT_FAMILY, size=FONT_SIZE)
    font_bold         = tkfont.Font(family=FONT_FAMILY, size=FONT_SIZE, weight="bold")
    font_italic       = tkfont.Font(family=FONT_FAMILY, size=FONT_SIZE, slant="italic")
    font_bold_italic  = tkfont.Font(family=FONT_FAMILY, size=FONT_SIZE, weight="bold", slant="italic")

    # Text widget (read-only, no border, matches background)
    tw = tk.Text(
        text_frame,
        wrap=tk.WORD,
        bg=BG_COLOR,
        fg=TEXT_COLOR,
        font=font_normal,
        borderwidth=0,
        highlightthickness=0,
        padx=4,
        pady=4,
        spacing1=2,
        spacing2=2,
        spacing3=4,
        cursor="arrow",
        selectbackground="#2a2a4e",
        selectforeground=TEXT_COLOR,
        width=1,
        height=1,
    )

    # Scrollbar
    scrollbar = tk.Scrollbar(text_frame, orient=tk.VERTICAL, command=tw.yview)
    tw.configure(yscrollcommand=scrollbar.set)

    # Define text tags for styling
    tw.tag_configure("normal",      font=font_normal,      foreground=TEXT_COLOR)
    tw.tag_configure("bold",        font=font_bold,        foreground=BOLD_COLOR)
    tw.tag_configure("italic",      font=font_italic,      foreground=TEXT_COLOR)
    tw.tag_configure("bold_italic", font=font_bold_italic, foreground=BOLD_COLOR)
    tw.tag_configure("bullet",      font=font_normal,      foreground=BULLET_COLOR)

    # Insert formatted text
    insert_rich_text(tw, text)

    # Make read-only
    tw.configure(state=tk.DISABLED)

    tw.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)

    # Mouse wheel scrolling (Linux)
    def on_button4(event):
        tw.yview_scroll(-3, "units")
    def on_button5(event):
        tw.yview_scroll(3, "units")
    tw.bind("<Button-4>", on_button4)
    tw.bind("<Button-5>", on_button5)

    # ── Position the window ──
    root.update_idletasks()

    req_w = min(MAX_WIDTH_PX, int(screen_w * 0.45))
    req_w = max(req_w, 450)

    tw.update_idletasks()
    content_h = frame.winfo_reqheight() + 40
    req_h = min(content_h, max_text_h)
    req_h = max(req_h, 500)  # Minimum height (doubled from 200 to 500)

    if POSITION == "top-right":
        x = screen_w - req_w - MARGIN
        y = MARGIN
    elif POSITION == "top-left":
        x = MARGIN
        y = MARGIN
    else:
        x = (screen_w - req_w) // 2
        y = MARGIN

    root.geometry(f"{req_w}x{req_h}+{x}+{y}")

    # Show scrollbar only if content overflows
    root.update_idletasks()
    if tw.yview() != (0.0, 1.0):
        scrollbar.pack(side=tk.RIGHT, fill=tk.Y)

    # ── Dragging ──
    drag_data = {"x": 0, "y": 0}

    def start_drag(event):
        drag_data["x"] = event.x
        drag_data["y"] = event.y

    def do_drag(event):
        dx = event.x - drag_data["x"]
        dy = event.y - drag_data["y"]
        root.geometry(f"+{root.winfo_x() + dx}+{root.winfo_y() + dy}")

    header_frame.bind("<ButtonPress-1>", start_drag)
    header_frame.bind("<B1-Motion>", do_drag)
    title_label.bind("<ButtonPress-1>", start_drag)
    title_label.bind("<B1-Motion>", do_drag)

    root.mainloop()


if __name__ == "__main__":
    text = get_text()
    if text:
        create_overlay(text)
