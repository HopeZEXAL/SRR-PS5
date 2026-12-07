"""SRR-PS5 builder: the window.

Pick your Sonic Riders disc image and a folder, press Build. The work is done by build.py (in this folder),
run as a program of its own; texture packs are added by texpack.py.
"""
import json
import os
from pathlib import Path
import queue
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

HERE = Path(__file__).resolve().parent
WINDOWS = os.name == 'nt'
TITLE_ID = 'PPSA48221'
NAVY, CARD, BLUE, GOLD, TEXT, SOFT = '#0f1630', '#18234a', '#3aa0ff', '#ffc23a', '#ffffff', '#aab4d8'
NO_WINDOW = subprocess.CREATE_NO_WINDOW if WINDOWS else 0
# The choices that are remembered (pictures). Kept outside the builder's folder, which a resumed build checks is
# unchanged.
SETTINGS = Path.home() / '.srr-ps5-builder.json'


def python_console():
    """python.exe beside pythonw.exe (the window runs under pythonw)."""
    exe = Path(sys.executable)
    if exe.name.lower() == 'pythonw.exe':
        candidate = exe.with_name('python.exe')
        if candidate.is_file():
            return str(candidate)
    return str(exe)


class App:
    def __init__(self, root):
        self.root = root
        self.process = None
        self.lines = queue.Queue()
        root.title('SRR-PS5 Builder - Sonic Riders for PS5')
        root.configure(bg=NAVY)
        root.minsize(660, 760)
        icon = HERE / 'icon.png'
        if icon.is_file():
            try:
                self.icon = tk.PhotoImage(file=str(icon)).subsample(4)
                root.iconphoto(True, self.icon)
            except tk.TclError:
                pass
        style = ttk.Style(root)
        try:
            style.theme_use('clam')
        except tk.TclError:
            pass
        style.configure('Bar.Horizontal.TProgressbar', troughcolor=CARD, background=GOLD, bordercolor=NAVY,
                        lightcolor=GOLD, darkcolor=GOLD, thickness=16)

        def label(parent, text, size=10, color=TEXT, bold=False):
            return tk.Label(parent, text=text, bg=parent['bg'], fg=color,
                            font=('Segoe UI', size, 'bold' if bold else 'normal'), anchor='w', justify='left')

        self.label = label
        head = tk.Frame(root, bg=NAVY)
        head.pack(fill='x', padx=24, pady=(20, 6))
        label(head, 'SRR-PS5 · SONIC RIDERS FOR PS5', 10, BLUE, True).pack(anchor='w')
        label(head, 'Builder', 22, TEXT, True).pack(anchor='w')
        label(head, 'Makes the PS5 title and its data folder from your own Sonic Riders (USA) disc image.\n'
                    'Nothing from the game is included in this builder.', 10, SOFT).pack(anchor='w', pady=(4, 0))

        form = tk.Frame(root, bg=CARD)
        form.pack(fill='x', padx=24, pady=10)
        self.disc = tk.StringVar()
        self.output = tk.StringVar(value=str(Path.home() / 'Desktop' / 'SRR-PS5'))
        for row, (title, var, pick) in enumerate((('Disc image (.iso)', self.disc, self.pick_disc),
                                                  ('Output folder', self.output, self.pick_output))):
            label(form, title, 10, SOFT).grid(row=row, column=0, sticky='w', padx=(14, 8), pady=8)
            tk.Entry(form, textvariable=var, bg=NAVY, fg=TEXT, insertbackground=TEXT, relief='flat',
                     font=('Segoe UI', 10)).grid(row=row, column=1, sticky='ew', pady=8, ipady=4)
            tk.Button(form, text='Browse…', command=pick, bg=NAVY, fg=TEXT, activebackground=BLUE, relief='flat',
                      padx=10).grid(row=row, column=2, padx=(8, 14), pady=8)
        form.columnconfigure(1, weight=1)

        # The title's pictures: the builder's own, or the player's image, cropped (art.py).
        import art
        self.settings = self.load_settings()
        self.art = {k: v for k, v in self.settings.get('art', {}).items()
                    if isinstance(v, dict) and Path(v.get('path', '')).is_file()}
        pictures = tk.Frame(root, bg=CARD)
        pictures.pack(fill='x', padx=24, pady=(0, 10))
        label(pictures, 'Title pictures', 10, SOFT).grid(row=0, column=0, sticky='w', padx=(14, 8), pady=(8, 2))
        self.picture_rows = {}
        for row, kind in enumerate(art.KINDS, start=1):
            label(pictures, kind['title'].replace('Title ', '').capitalize(), 10, TEXT).grid(
                row=row, column=0, sticky='w', padx=(14, 8), pady=6)
            thumb = tk.Label(pictures, bg=NAVY)
            thumb.grid(row=row, column=1, sticky='w', pady=6)
            name = label(pictures, '', 9, SOFT)
            name.grid(row=row, column=2, sticky='w', padx=10)
            for column, (text, command) in enumerate((('Choose…', self.choose_picture), ('Crop', self.crop_picture),
                                                      ('None' if kind.get('free') else 'Default',
                                                       self.default_picture)), start=3):
                tk.Button(pictures, text=text, command=lambda k=kind, c=command: c(k), bg=NAVY, fg=TEXT,
                          activebackground=BLUE, relief='flat', padx=10).grid(
                    row=row, column=column, padx=(4, 14 if column == 5 else 4), pady=6)
            self.picture_rows[kind['name']] = (thumb, name)
            self.show_picture(kind)
        pictures.columnconfigure(2, weight=1)

        self.data = tk.BooleanVar(value=True)
        tk.Checkbutton(root, text='Also copy the disc image into the data folder (srr-ps5\\baserom)', variable=self.data,
                       bg=NAVY, fg=TEXT, selectcolor=CARD, activebackground=NAVY, activeforeground=TEXT,
                       font=('Segoe UI', 10)).pack(anchor='w', padx=20)
        self.fresh = tk.BooleanVar(value=False)
        tk.Checkbutton(root, text='Start over (ignore an unfinished build in the output folder)', variable=self.fresh,
                       bg=NAVY, fg=TEXT, selectcolor=CARD, activebackground=NAVY, activeforeground=TEXT,
                       font=('Segoe UI', 10)).pack(anchor='w', padx=20)

        buttons = tk.Frame(root, bg=NAVY)
        buttons.pack(fill='x', padx=24, pady=(12, 8))
        self.build_button = tk.Button(buttons, text='Build', command=self.start, bg=GOLD, fg=NAVY,
                                      activebackground=BLUE, relief='flat', font=('Segoe UI', 12, 'bold'),
                                      padx=26, pady=6)
        self.build_button.pack(side='left')
        self.pack_button = tk.Button(buttons, text='Add texture pack…', command=self.add_pack, bg=CARD, fg=TEXT,
                                     activebackground=BLUE, relief='flat', font=('Segoe UI', 10), padx=14, pady=6)
        self.pack_button.pack(side='left', padx=(12, 0))
        self.step = label(root, 'Ready.', 11, TEXT, True)
        self.step.pack(fill='x', padx=24)
        self.bar = ttk.Progressbar(root, style='Bar.Horizontal.TProgressbar', maximum=100)
        self.bar.pack(fill='x', padx=24, pady=8)
        self.note = label(root, 'The first build takes about 5 to 20 minutes, depending on your PC.\n'
                                'Texture packs (Dolphin format, optional) go into the data folder: add them after a '
                                'build, then turn them on or off in the game\'s Mods page.', 9, SOFT)
        self.note.pack(fill='x', padx=24)
        root.protocol('WM_DELETE_WINDOW', self.close)
        root.after(100, self.poll)

    # ---- remembered choices ----
    def load_settings(self):
        try:
            return json.loads(SETTINGS.read_text(encoding='utf-8'))
        except (OSError, ValueError):
            return {}

    def save_settings(self):
        self.settings['art'] = self.art
        try:
            SETTINGS.write_text(json.dumps(self.settings, indent=1), encoding='utf-8')
        except OSError:
            pass

    # ---- the title's pictures ----
    def show_picture(self, kind):
        import art
        thumb, name = self.picture_rows[kind['name']]
        chosen = self.art.get(kind['name'])
        if not chosen and kind.get('free'):
            thumb.photo = None
            thumb.configure(image='', text='  none  ', fg=SOFT)
            name.configure(text='No logo')
            return
        source = chosen['path'] if chosen else art.default_picture(HERE, kind)
        picture = art.thumbnail(source, chosen and chosen.get('box'), kind, place=chosen and chosen.get('place'))
        thumb.photo = picture
        thumb.configure(image=picture or '', text='' if picture else '(none)', fg=SOFT)
        name.configure(text=Path(chosen['path']).name if chosen else 'The builder\'s own')

    def choose_picture(self, kind):
        import art
        path = filedialog.askopenfilename(title=f'An image for the {kind["title"].lower()}', filetypes=art.IMAGE_TYPES)
        if not path:
            return
        try:
            box = art.crop_window(self.root, path, kind, colours=(NAVY, TEXT, SOFT, GOLD, CARD))
        except Exception as error:
            messagebox.showerror('Builder', f'That image could not be opened:\n\n{error}')
            return
        if box:
            chosen = {'path': path, 'box': box}
            if kind.get('free'):
                place = self.place_logo(path, box, None)
                if not place:
                    return
                chosen['place'] = place
            self.art[kind['name']] = chosen
            self.save_settings()
            self.show_picture(kind)

    def place_logo(self, path, box, place):
        """The logo's place on the start screen, over the background chosen."""
        import art
        background = self.art.get('background')
        backdrop = (art.backdrop_image(background['path'], background.get('box')) if background else
                    art.backdrop_image(art.default_picture(HERE, art.BACKGROUND), None))
        return art.place_window(self.root, path, box, place, backdrop, (NAVY, TEXT, SOFT, GOLD, CARD))

    def crop_picture(self, kind):
        import art
        chosen = self.art.get(kind['name'])
        if not chosen:
            messagebox.showinfo('Builder', f'Choose an image for the {kind["title"].lower()} first.')
            return
        try:
            box = art.crop_window(self.root, chosen['path'], kind, chosen.get('box'), (NAVY, TEXT, SOFT, GOLD, CARD))
        except Exception as error:
            messagebox.showerror('Builder', f'That image could not be opened:\n\n{error}')
            return
        if box:
            if kind.get('free'):
                place = self.place_logo(chosen['path'], box, chosen.get('place') if box == chosen.get('box') else None)
                if not place:
                    return
                chosen['place'] = place
            chosen['box'] = box
            self.save_settings()
            self.show_picture(kind)

    def default_picture(self, kind):
        self.art.pop(kind['name'], None)
        self.save_settings()
        self.show_picture(kind)

    def pick_disc(self):
        path = filedialog.askopenfilename(title='Your Sonic Riders (USA) disc image',
                                          filetypes=[('Disc image', '*.iso'), ('All files', '*.*')])
        if path:
            self.disc.set(path)

    def pick_output(self):
        path = filedialog.askdirectory(title=f'Where to put {TITLE_ID} and srr-ps5')
        if path:
            self.output.set(path)

    def busy(self, on, text=None):
        state = 'disabled' if on else 'normal'
        self.build_button.configure(state=state, text=text if on and text else 'Build')
        self.pack_button.configure(state=state)

    def start(self):
        disc, output = self.disc.get().strip(), self.output.get().strip()
        if not disc or not Path(disc).is_file():
            messagebox.showerror('Builder', 'Pick your disc image (.iso) first.')
            return
        if not output:
            messagebox.showerror('Builder', 'Pick an output folder.')
            return
        args = [python_console(), str(HERE / 'build.py'), disc, output]
        if not self.data.get():
            args.append('--skip-data')
        if self.fresh.get():
            args.append('--fresh')
        for name, chosen in self.art.items():
            args += [f'--{name}', chosen['path'], f'--{name}-crop', ','.join(str(int(v)) for v in chosen['box'])]
            if chosen.get('place'):
                args += [f'--{name}-place', ','.join(str(int(v)) for v in chosen['place'])]
        self.process = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                        creationflags=NO_WINDOW, cwd=str(HERE))
        self.busy(True, 'Building…')
        self.bar['value'] = 0
        self.last_error = ''
        threading.Thread(target=self.read, daemon=True).start()

    def add_pack(self):
        output = self.output.get().strip()
        if not output:
            messagebox.showerror('Builder', 'Pick the output folder first (the pack goes into its srr-ps5 folder).')
            return
        choice = messagebox.askyesnocancel('Add texture pack',
                                           'Is the pack a downloaded file (.zip, .7z or .rar)?\n\n'
                                           'Yes: pick the file.   No: pick an unpacked folder.')
        if choice is None:
            return
        if choice:
            pack = filedialog.askopenfilename(title='The texture pack you downloaded',
                                              filetypes=[('Texture pack', '*.zip *.7z *.rar'), ('All files', '*.*')])
        else:
            pack = filedialog.askdirectory(title='The unpacked texture pack folder')
        if not pack:
            return
        data = Path(output) / 'srr-ps5'
        self.busy(True)
        self.step.configure(text='Adding the texture pack… (big packs take a minute or two)')
        self.bar.configure(mode='indeterminate')
        self.bar.start(12)

        def work():
            result = subprocess.run([python_console(), str(HERE / 'texpack.py'), pack, str(data)], capture_output=True,
                                    text=True, creationflags=NO_WINDOW, cwd=str(HERE))
            lines = (result.stdout + result.stderr).strip().splitlines()
            self.root.after(0, lambda: self.pack_done(lines[-1] if lines else 'ERROR no result', data))

        threading.Thread(target=work, daemon=True).start()

    def pack_done(self, line, data):
        self.bar.stop()
        self.bar.configure(mode='determinate')
        self.bar['value'] = 0
        self.busy(False)
        if line.startswith('OK '):
            folder, _, count = line[3:].partition('\t')
            self.step.configure(text=f'Texture pack added: {folder}.')
            messagebox.showinfo('Add texture pack', f'Added "{folder}": {count} textures, in\n{data / "mods" / folder}\n\n'
                                                    'Copy the srr-ps5 folder (or just its mods folder) to /data/srr-ps5 '
                                                    'on the console. The pack is on; the game\'s Mods page turns it off.')
        else:
            self.step.configure(text='The texture pack was not added.')
            messagebox.showerror('Add texture pack', line.removeprefix('ERROR ').strip())

    def read(self):
        for line in self.process.stdout:
            self.lines.put(line.rstrip('\n'))
        self.lines.put(None)

    def poll(self):
        try:
            while True:
                line = self.lines.get_nowait()
                if line is None:
                    self.finished()
                    break
                if line.startswith('STEP '):
                    number, _, text = line[5:].partition(' ')
                    self.step.configure(text=f'Step {number}: {text}')
                    self.bar.stop()  # a moving bar until the step says how far along it is
                    self.bar.configure(mode='indeterminate')
                    self.bar.start(12)
                elif line.startswith('PERCENT '):
                    if str(self.bar['mode']) != 'determinate':
                        self.bar.stop()
                        self.bar.configure(mode='determinate')
                    self.bar['value'] = float(line.split()[1])
                elif line.startswith('RESUME '):
                    self.note.configure(text='Carrying on from the last build: finished steps are skipped.')
                elif line.startswith('DONE '):
                    self.done_minutes = line.split()[1]
                elif line.strip():
                    self.last_error = line
        except queue.Empty:
            pass
        self.root.after(100, self.poll)

    def finished(self):
        code = self.process.wait()
        self.process = None
        self.bar.stop()
        self.bar.configure(mode='determinate')
        self.busy(False)
        output = Path(self.output.get())
        if code == 0:
            self.bar['value'] = 100
            self.step.configure(text='Done.')
            data = ('and copy ' + str(output / 'srr-ps5') + ' to /data/srr-ps5 on the console.'
                    if self.data.get() else 'and put your disc image in /data/srr-ps5/baserom on the console.')
            messagebox.showinfo('Builder', f'Finished in {getattr(self, "done_minutes", "?")} minutes.\n\n'
                                           f'Copy {output / TITLE_ID} to /data/homebrew on the console, {data}\n\n'
                                           'The title contains game code made from your disc: keep it to yourself.')
            if WINDOWS:
                os.startfile(output)
        else:
            self.step.configure(text='The build stopped.')
            message = self.last_error.removeprefix('ERROR ')
            messagebox.showerror('Builder', f'The build stopped:\n\n{message}\n\n'
                                            f'Details are in {output / "srr-build.log"}.\n\n'
                                            'Press Build again to carry on from where it stopped.')

    def close(self):
        if self.process and messagebox.askyesno('Builder', 'A build is running. Stop it and close?'):
            self.process.kill()
        elif self.process:
            return
        self.root.destroy()


def main():
    root = tk.Tk()
    App(root)
    root.mainloop()


if __name__ == '__main__':
    main()
