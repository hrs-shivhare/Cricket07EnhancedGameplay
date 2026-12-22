using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.Linq;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace Cricket07EnhancedGameplayEditor
{
    internal static class Program
    {
        public const string Title = "Cricket 07 EnhancedGameplay Editor";

        [STAThread]
        private static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            string folder = AppDomain.CurrentDomain.BaseDirectory;

            try
            {
                var sliders = new IniFile(folder, IniFile.SlidersName);
                var settings = new IniFile(folder, IniFile.SettingsName);
                sliders.CreateIfMissing();
                settings.CreateIfMissing();
                using (var editor = new EditorForm(sliders, settings))
                    Application.Run(editor);
            }
            catch (Exception error)
            {
                MessageBox.Show("Could not open the editor in " + folder + "\r\n\r\n" + error.Message,
                    Title, MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
        }
    }

    internal sealed class EditorForm : Form
    {
        private static readonly Color SavedColor = Color.FromArgb(18, 102, 74);
        private static readonly Color ModifiedColor = Color.FromArgb(145, 76, 0);
        private static readonly Color ErrorColor = Color.FromArgb(158, 38, 42);

        private readonly Button save = new Button { Name = "SaveButton", Text = "&Save", Width = 94, Height = 31 };
        private readonly Label status = new Label { Name = "SaveStatus", AutoSize = true, Margin = new Padding(12, 0, 12, 0) };
        private readonly ToolTip tips = new ToolTip { AutoPopDelay = 12000 };
        private readonly List<ValueRow> rows = new List<ValueRow>();
        private readonly IniFile sliders;
        private readonly IniFile settings;

        public EditorForm(IniFile sliders, IniFile settings)
        {
            this.sliders = sliders;
            this.settings = settings;
            Text = Program.Title;
            Font = new Font("Segoe UI", 9.5F);
            AutoScaleMode = AutoScaleMode.Font;
            StartPosition = FormStartPosition.CenterScreen;
            ClientSize = new Size(880, 720);
            MinimumSize = new Size(760, 460);

            var tabs = new TabControl { Name = "EditorTabs", Dock = DockStyle.Fill, Padding = new Point(18, 6) };
            tabs.TabPages.Add(CreateTab("Sliders", sliders));
            tabs.TabPages.Add(CreateTab("Settings", settings));
            tabs.SelectedIndex = 0;
            Controls.Add(tabs);

            var toolbar = new TableLayoutPanel {
                Name = "Toolbar", Dock = DockStyle.Top, Height = 65, ColumnCount = 3, RowCount = 1,
                Padding = new Padding(16, 0, 15, 0), BackColor = SystemColors.Control
            };
            toolbar.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            toolbar.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            toolbar.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            toolbar.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            toolbar.Controls.Add(new Label {
                Text = "EnhancedGameplay", Font = new Font(Font.FontFamily, 15, FontStyle.Bold),
                Anchor = AnchorStyles.Left, AutoSize = true
            }, 0, 0);
            status.Anchor = AnchorStyles.Left;
            save.Anchor = AnchorStyles.Right;
            toolbar.Controls.Add(status, 1, 0);
            toolbar.Controls.Add(save, 2, 0);
            Controls.Add(toolbar);

            tips.SetToolTip(save, "Write both INI files beside this editor (Ctrl+S).");
            save.Click += delegate { SaveChanges(); };
            UpdateStatus();
        }

        private TabPage CreateTab(string title, IniFile file)
        {
            var tab = new TabPage(title) { Name = title + "Tab", Padding = new Padding(5), UseVisualStyleBackColor = true };
            var scroll = new Panel { Dock = DockStyle.Fill, AutoScroll = true, Padding = new Padding(10, 7, 10, 4) };
            var sections = new TableLayoutPanel {
                Dock = DockStyle.Top, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink,
                ColumnCount = 1, RowCount = 0, Margin = Padding.Empty
            };
            sections.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));

            foreach (var section in file.Defaults.Entries.GroupBy(entry => entry.Section))
            {
                var group = new GroupBox {
                    Name = section.Key + "Group", Text = SectionTitle(section.Key), AccessibleDescription = "[" + section.Key + "]",
                    Dock = DockStyle.Fill, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink,
                    Margin = new Padding(1, 3, 1, 10), Padding = new Padding(9, 6, 9, 6)
                };
                var grid = new TableLayoutPanel {
                    ColumnCount = 4, RowCount = 0, Dock = DockStyle.Top, Margin = Padding.Empty,
                    AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink
                };
                grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 51));
                grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 49));
                grid.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, file.IsSliderFile ? 78 : 114));
                grid.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 76));

                foreach (IniEntry entry in section)
                {
                    var row = new ValueRow(file, entry);
                    row.AddTo(grid);
                    row.LoadValue(tips);
                    row.Changed += UpdateStatus;
                    rows.Add(row);
                }

                sections.RowStyles.Add(new RowStyle(SizeType.AutoSize));
                sections.Controls.Add(group, 0, sections.RowCount++);
                group.Controls.Add(grid);
            }

            scroll.Controls.Add(sections);
            tab.Controls.Add(scroll);
            return tab;
        }

        private static string SectionTitle(string section)
        {
            return Regex.Replace(section, "(?<=[a-z])(?=[A-Z])", " ");
        }

        private void UpdateStatus()
        {
            int changed = 0;
            foreach (ValueRow row in rows)
            {
                row.ShowChange();
                if (row.IsChanged)
                    changed++;
            }
            save.Enabled = changed > 0;
            status.Text = changed == 0 ? "Saved" : "Modified (" + changed + ")";
            status.ForeColor = changed == 0 ? SavedColor : ModifiedColor;
        }

        private bool SaveChanges()
        {
            var pending = rows.Where(row => row.IsChanged).ToList();
            foreach (ValueRow row in pending)
            {
                string error = row.ValidateValue();
                if (error == null)
                    continue;

                row.FocusInput();
                MessageBox.Show(this, error, Program.Title, MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return false;
            }

            try
            {
                var sliderChanges = pending.Where(row => row.File == sliders).ToDictionary(row => row.Entry, row => row.CurrentValue);
                var settingChanges = pending.Where(row => row.File == settings).ToDictionary(row => row.Entry, row => row.CurrentValue);
                IniFile.SavePair(sliders, sliderChanges, settings, settingChanges);
            }
            catch (Exception error)
            {
                MessageBox.Show(this, "Could not save both INI files.\r\n\r\n" + error.Message,
                    Program.Title, MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return false;
            }

            foreach (ValueRow row in rows)
                row.LoadValue(tips);
            UpdateStatus();
            return true;
        }

        protected override bool ProcessCmdKey(ref Message message, Keys keyData)
        {
            if (keyData == (Keys.Control | Keys.S))
            {
                SaveChanges();
                return true;
            }
            return base.ProcessCmdKey(ref message, keyData);
        }

        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            base.OnFormClosing(e);
            if (e.Cancel || !rows.Any(row => row.IsChanged))
                return;

            DialogResult answer = MessageBox.Show(this, "Save your changes before closing?", Program.Title,
                MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question, MessageBoxDefaultButton.Button1);
            e.Cancel = answer == DialogResult.Cancel || (answer == DialogResult.Yes && !SaveChanges());
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
                tips.Dispose();
            base.Dispose(disposing);
        }

        private sealed class ValueRow
        {
            private readonly string label;
            private readonly CheckBox toggle;
            private readonly TextBox input;
            private readonly TrackBar track;
            private readonly Label indicator = new Label { AutoSize = true, Anchor = AnchorStyles.Left };
            private readonly Label info = new Label {
                Text = "ⓘ", AutoSize = true, Anchor = AnchorStyles.Left,
                Margin = new Padding(3, 3, 0, 3), ForeColor = SystemColors.HotTrack, Cursor = Cursors.Help
            };
            private string original;
            private bool loading;

            public readonly IniFile File;
            public readonly IniEntry Entry;
            public event Action Changed;

            public ValueRow(IniFile file, IniEntry entry)
            {
                File = file;
                Entry = entry;
                label = DisplayName(entry.Key);
                indicator.Name = entry.Key + "Status";
                info.Name = entry.Key + "Info";
                info.AccessibleName = label + " information";

                if (File.IsToggle(entry))
                {
                    toggle = new CheckBox { Name = entry.Key, Text = label, AutoSize = true, Anchor = AnchorStyles.Left };
                    toggle.CheckStateChanged += delegate { NotifyChange(); };
                    return;
                }

                input = new TextBox {
                    Name = entry.Key, AccessibleName = label, Dock = DockStyle.Fill,
                    Margin = new Padding(4, 6, 6, 3), TextAlign = HorizontalAlignment.Right
                };
                if (File.IsSliderFile)
                {
                    track = new TrackBar {
                        Name = entry.Key + "Slider", AccessibleName = label + " slider", Minimum = 0, Maximum = 100,
                        SmallChange = 1, LargeChange = 10, TickStyle = TickStyle.None, AutoSize = false,
                        Dock = DockStyle.Fill, Margin = new Padding(1, 4, 1, 4)
                    };
                    track.ValueChanged += delegate {
                        if (!loading)
                            input.Text = track.Value.ToString(CultureInfo.InvariantCulture);
                    };
                }

                input.TextChanged += delegate {
                    if (loading)
                        return;
                    UpdateTrack();
                    NotifyChange();
                };
            }

            public string CurrentValue
            {
                get
                {
                    if (toggle == null)
                    {
                        string text = input.Text.Trim();
                        return text == original ? original : NormalizeNumber(text);
                    }
                    return toggle.Checked ? "1" : "0";
                }
            }

            public bool IsChanged
            {
                get
                {
                    string value = CurrentValue;
                    if (String.Equals(original, value, StringComparison.Ordinal))
                        return false;
                    double loadedValue, currentValue;
                    return toggle != null || !IniFile.TryNumber(original, out loadedValue) ||
                        !IniFile.TryNumber(value, out currentValue) || currentValue != loadedValue;
                }
            }

            public void AddTo(TableLayoutPanel grid)
            {
                int row = grid.RowCount++;
                grid.RowStyles.Add(new RowStyle(SizeType.Absolute, File.IsSliderFile ? 38 : 36));
                var caption = new FlowLayoutPanel {
                    AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, WrapContents = false,
                    Anchor = AnchorStyles.Left, Margin = Padding.Empty
                };
                if (toggle != null)
                {
                    caption.Controls.Add(toggle);
                    grid.Controls.Add(caption, 0, row);
                    grid.SetColumnSpan(caption, 3);
                }
                else
                {
                    caption.Controls.Add(new Label {
                        Text = label, AutoSize = true, Anchor = AnchorStyles.Left, Margin = new Padding(3, 3, 0, 3)
                    });
                    grid.Controls.Add(caption, 0, row);
                    if (track != null)
                        grid.Controls.Add(track, 1, row);
                    else
                        grid.SetColumnSpan(caption, 2);
                    grid.Controls.Add(input, 2, row);
                }
                caption.Controls.Add(info);
                grid.Controls.Add(indicator, 3, row);
            }

            public void LoadValue(ToolTip tips)
            {
                loading = true;
                original = File.GetValue(Entry);
                if (toggle != null)
                    toggle.Checked = original == "1";
                else
                    input.Text = original;
                loading = false;
                UpdateTrack();

                string help = "[" + Entry.Section + "] " + Entry.Key;
                string[] comments = File.GetComments(Entry);
                if (comments.Length > 0)
                    help += Environment.NewLine + String.Join(Environment.NewLine,
                        comments.Select(comment => comment.Trim().TrimStart(';', '#').Trim()));
                if (File.IsSliderFile)
                    help += Environment.NewLine + "0–100. Type a value for finer adjustment.";
                else if (comments.Length == 0 && toggle != null)
                    help += Environment.NewLine + "0 = Off. 1 = On.";
                info.AccessibleDescription = help;
                tips.SetToolTip(info, help);
            }

            public void ShowChange()
            {
                bool invalid = ValidateValue() != null;
                indicator.Text = invalid ? "Invalid" : IsChanged ? "Modified" : String.Empty;
                indicator.ForeColor = invalid ? ErrorColor : ModifiedColor;
            }

            public string ValidateValue()
            {
                string error = File.ValueError(Entry, CurrentValue);
                return error == null ? null : label + " " + error;
            }

            public void FocusInput()
            {
                Control control = (Control)toggle ?? input;
                Control page = control.Parent;
                while (page != null && !(page is TabPage))
                    page = page.Parent;
                if (page != null)
                    ((TabControl)page.Parent).SelectedTab = (TabPage)page;
                control.Focus();
            }

            private void UpdateTrack()
            {
                if (track == null)
                    return;
                double number;
                if (!IniFile.TryNumber(CurrentValue, out number))
                    IniFile.TryNumber(Entry.Value, out number);
                loading = true;
                track.Value = (int)Math.Round(Math.Max(0, Math.Min(100, number)), MidpointRounding.AwayFromZero);
                loading = false;
            }

            private void NotifyChange()
            {
                if (!loading && Changed != null)
                    Changed();
            }

            private static string NormalizeNumber(string value)
            {
                return value.Replace(CultureInfo.CurrentCulture.NumberFormat.NumberDecimalSeparator, ".");
            }

            private static string DisplayName(string key)
            {
                if (key == "EnableCPUvsCPU")
                    return "Enable CPU vs CPU";
                if (key == "EnableDynamicFieldingRoatitions")
                    return "Enable Dynamic Fielding Rotations";
                return Regex.Replace(key, "(?<=[a-z0-9])(?=[A-Z])", " ").Replace("Cpu", "CPU");
            }
        }
    }
}
