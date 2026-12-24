"""Driving Strikers DC99 patcher for Windows (also runs anywhere Python does).

Drop your own Driving Strikers CDI on it, or start it and pick the file. The patched disc is
written next to the original, which is never changed. A folder called "extras" beside the patcher,
laid out like the disc (extras/assets/...), adds or replaces files.

Nothing from the original game is in here: only the DC99 build of the open source program.
"""
import io, os, sys, threading, traceback
from contextlib import redirect_stdout

BUNDLE = getattr(sys, "_MEIPASS", os.path.dirname(os.path.abspath(__file__)))
BESIDE = os.path.dirname(os.path.abspath(sys.executable if getattr(sys, "frozen", False) else __file__))
OUTPUT = "Driving Strikers DC99.cdi"
sys.path[:0] = [BUNDLE, os.path.dirname(BUNDLE)]
import ds_cdi_patch


def run(source):
    """-> (worked, message)"""
    out = os.path.join(os.path.dirname(os.path.abspath(source)), OUTPUT)
    if os.path.basename(source).lower() == OUTPUT.lower():
        return False, "That's an already patched disc.\nPlease pick your original Driving Strikers CDI."
    part, text = out + ".part", io.StringIO()
    folders = [os.path.join(BUNDLE, "disc")]
    extras = os.path.join(BESIDE, "extras")
    if os.path.isdir(extras):
        folders.append(extras)
    try:
        with redirect_stdout(text):
            ds_cdi_patch.patch(source, os.path.join(BUNDLE, "1ST_READ.BIN"), part, folders)
        os.replace(part, out)
        return True, f"Done!\n\n{out}\n\nCopy it to your GDEMU SD card or burn it to a CD-R."
    except SystemExit as e:
        return False, str(e.code)
    except PermissionError:
        return False, f"Can't write to this folder:\n{os.path.dirname(out)}\n\nMove the CDI somewhere else, like the Desktop, and try again."
    except Exception:
        return False, "Something went wrong:\n\n" + traceback.format_exc()[-800:]
    finally:
        if os.path.exists(part):
            os.remove(part)


def main():
    if "--check" in sys.argv:       # used by the automatic build
        need = [os.path.join(BUNDLE, p) for p in ("1ST_READ.BIN", "disc/assets/dc99/server.txt", "disc/assets/dc99/funcs.bin")]
        sys.exit(0 if all(os.path.getsize(p) for p in need) else 1)

    import tkinter as tk
    from tkinter import filedialog, messagebox
    root = tk.Tk()
    root.title("Driving Strikers DC99")
    root.resizable(False, False)
    label = tk.Label(root, text="Pick your Driving Strikers CDI", font=("Segoe UI", 12), padx=40, pady=30)
    label.pack()
    root.update()

    source = sys.argv[1] if len(sys.argv) > 1 else filedialog.askopenfilename(
        parent=root, title="Pick your Driving Strikers CDI", filetypes=[("Dreamcast CDI", "*.cdi"), ("All files", "*.*")])
    if not source:
        return
    label.config(text="Patching, this takes a few seconds...")
    result = []
    threading.Thread(target=lambda: result.append(run(source)), daemon=True).start()

    def poll():
        if not result:
            return root.after(100, poll)
        worked, message = result[0]
        (messagebox.showinfo if worked else messagebox.showerror)("Driving Strikers DC99", message, parent=root)
        root.destroy()
    poll()
    root.mainloop()


if __name__ == "__main__":
    main()
