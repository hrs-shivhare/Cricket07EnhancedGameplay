using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;

namespace Cricket07EnhancedGameplayEditor
{
    internal sealed class IniEntry
    {
        public readonly string Section;
        public readonly string Key;
        public readonly string Value;
        public readonly string[] Comments;
        public readonly int ValueStart;
        public readonly int ValueLength;

        public IniEntry(string section, string key, string value, string[] comments, int valueStart)
        {
            Section = section;
            Key = key;
            Value = value;
            Comments = comments;
            ValueStart = valueStart;
            ValueLength = value.Length;
        }
    }

    internal sealed class IniDocument
    {
        private static readonly Regex Lines = new Regex(@"[^\r\n]*(?:\r\n|\r|\n|$)");
        private static readonly Encoding StrictUtf8 = new UTF8Encoding(false, true);
        private static readonly Encoding[] BomEncodings = {
            Encoding.UTF32, new UTF32Encoding(true, true), Encoding.UTF8,
            Encoding.Unicode, Encoding.BigEndianUnicode
        };

        private readonly string content;
        private readonly Encoding encoding;
        private readonly byte[] preamble;
        private readonly List<IniEntry> entries = new List<IniEntry>();
        private readonly Dictionary<string, IniEntry> byKey =
            new Dictionary<string, IniEntry>(StringComparer.OrdinalIgnoreCase);

        public IEnumerable<IniEntry> Entries { get { return entries; } }

        private IniDocument(string content, Encoding encoding, byte[] preamble)
        {
            this.content = content;
            this.encoding = encoding;
            this.preamble = preamble;
            Parse();
        }

        public static IniDocument FromBytes(byte[] bytes)
        {
            foreach (Encoding candidate in BomEncodings)
            {
                byte[] bom = candidate.GetPreamble();
                if (bytes.Take(bom.Length).SequenceEqual(bom))
                    return new IniDocument(candidate.GetString(bytes, bom.Length, bytes.Length - bom.Length), candidate, bom);
            }

            try
            {
                return new IniDocument(StrictUtf8.GetString(bytes), StrictUtf8, new byte[0]);
            }
            catch (DecoderFallbackException)
            {
                return new IniDocument(Encoding.Default.GetString(bytes), Encoding.Default, new byte[0]);
            }
        }

        public byte[] ToBytes()
        {
            return preamble.Concat(encoding.GetBytes(content)).ToArray();
        }

        public IniEntry Find(string section, string key)
        {
            IniEntry entry;
            return byKey.TryGetValue(section + "\0" + key, out entry) ? entry : null;
        }

        public IniDocument WithValues(Dictionary<IniEntry, string> values)
        {
            var text = new StringBuilder(content);
            var replacements = values.Select(pair => new { Entry = Find(pair.Key.Section, pair.Key.Key), pair.Value })
                .OrderByDescending(pair => pair.Entry.ValueStart);

            foreach (var replacement in replacements)
            {
                text.Remove(replacement.Entry.ValueStart, replacement.Entry.ValueLength);
                text.Insert(replacement.Entry.ValueStart, replacement.Value);
            }

            return new IniDocument(text.ToString(), encoding, preamble);
        }

        private void Parse()
        {
            string section = null;
            var comments = new List<string>();
            var sections = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            int lineNumber = 0;

            foreach (Match line in Lines.Matches(content))
            {
                lineNumber++;
                string raw = line.Value.TrimEnd('\r', '\n');
                string text = raw.Trim();
                if (text.IndexOf('\0') >= 0)
                    throw new InvalidDataException("Invalid character on line " + lineNumber + ".");
                if (IsComment(text))
                {
                    comments.Add(raw);
                    continue;
                }

                if (text.StartsWith("[", StringComparison.Ordinal))
                {
                    int closeBracket = text.IndexOf(']');
                    if (closeBracket < 2)
                        throw new InvalidDataException("Invalid section header on line " + lineNumber + ".");
                    section = text.Substring(1, closeBracket - 1).Trim();
                    string suffix = text.Substring(closeBracket + 1).TrimStart();
                    if (section.Length == 0 || (suffix.Length > 0 && !IsComment(suffix)))
                        throw new InvalidDataException("Invalid section header on line " + lineNumber + ".");
                    if (!sections.Add(section))
                        throw new InvalidDataException("Duplicate section [" + section + "] on line " + lineNumber + ".");
                }
                else if (text.Length > 0)
                {
                    int equals = raw.IndexOf('=');
                    if (section == null || text[0] == '=' || equals < 0)
                        throw new InvalidDataException("Expected a key=value entry within a section on line " + lineNumber + ".");
                    ParseEntry(section, raw, equals, line.Index, comments.ToArray());
                }
                comments.Clear();
            }
        }

        private static bool IsComment(string text)
        {
            return text.Length > 0 && (text[0] == ';' || text[0] == '#');
        }

        private void ParseEntry(string section, string raw, int equals, int lineStart, string[] comments)
        {
            string key = raw.Substring(0, equals).Trim();
            int start = equals + 1;
            int end = raw.IndexOfAny(new[] { ';', '#' }, start);
            if (end < 0)
                end = raw.Length;
            else
                comments = comments.Concat(new[] { raw.Substring(end) }).ToArray();
            while (start < end && Char.IsWhiteSpace(raw[start]))
                start++;
            while (end > start && Char.IsWhiteSpace(raw[end - 1]))
                end--;
            if (end - start >= 2 && (raw[start] == '"' || raw[start] == '\'') && raw[start] == raw[end - 1])
            {
                start++;
                end--;
            }

            if (Find(section, key) != null)
                throw new InvalidDataException("Duplicate entry [" + section + "] " + key + ".");

            var entry = new IniEntry(section, key, raw.Substring(start, end - start), comments, lineStart + start);
            entries.Add(entry);
            byKey.Add(section + "\0" + key, entry);
        }
    }

    internal sealed class IniFile
    {
        public const string SlidersName = "GameplaySliders.ini";
        public const string SettingsName = "GameplaySettings.ini";
        public readonly string Name;
        public readonly IniDocument Defaults;
        public bool IsSliderFile { get { return Name == SlidersName; } }
        private readonly string path;
        private readonly byte[] template;
        private IniDocument loaded;

        public IniFile(string directory, string name)
        {
            Name = name;
            path = Path.Combine(directory, name);
            using (Stream resource = Assembly.GetExecutingAssembly().GetManifestResourceStream(name))
            {
                if (resource == null)
                    throw new InvalidOperationException("The executable is missing its " + name + " defaults.");
                template = ReadAll(resource);
            }

            Defaults = IniDocument.FromBytes(template);
            loaded = ReadDisk();
            Validate(loaded ?? Defaults);
        }

        public void CreateIfMissing()
        {
            if (loaded != null)
                return;

            try
            {
                using (var write = new StagedWrite(path, template, false))
                    write.Commit(false);
                loaded = Defaults;
            }
            catch (IOException)
            {
                // An editor that created the file first keeps its version.
                loaded = ReadDisk();
                if (loaded == null)
                    throw;
                Validate(loaded);
            }
        }

        public string GetValue(IniEntry entry)
        {
            return loaded.Find(entry.Section, entry.Key).Value;
        }

        public string[] GetComments(IniEntry entry)
        {
            string[] comments = CommentsFor(entry);
            if (comments.Length > 0 || IsToggle(entry) || IsSliderFile)
                return comments;

            string sharedKey = IsBallLength(entry) ? "CpuBallLengthShort" : "LimitedOversOffside";
            return CommentsFor(Defaults.Find(entry.Section, sharedKey));
        }

        private string[] CommentsFor(IniEntry entry)
        {
            string[] comments = loaded.Find(entry.Section, entry.Key).Comments;
            return comments.Length > 0 ? comments : entry.Comments;
        }

        public bool IsToggle(IniEntry entry)
        {
            return !IsSliderFile && entry.Section != "WideLimits" && !IsBallLength(entry);
        }

        private static bool IsBallLength(IniEntry entry)
        {
            return entry.Key.StartsWith("CpuBallLength", StringComparison.Ordinal);
        }

        public static bool TryNumber(string value, out double number)
        {
            return Double.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out number) &&
                !Double.IsNaN(number) && !Double.IsInfinity(number);
        }

        public string ValueError(IniEntry entry, string value)
        {
            if (IsToggle(entry))
                return value == "0" || value == "1" ? null : "must use 0 or 1.";

            double number;
            bool parsed = TryNumber(value, out number);
            if (IsSliderFile)
                return parsed && number >= 0 && number <= 100 ? null : "must be a number from 0 to 100.";
            if (IsBallLength(entry))
                return parsed && number >= 0 && number <= 10.06 ? null : "must be a number from 0 to 10.06 metres.";
            return parsed && number >= 0 && number <= Single.MaxValue && (number == 0 || (float)number != 0)
                ? null : "must be a finite, nonnegative distance in metres.";
        }

        private void Validate(IniDocument document)
        {
            var missing = Defaults.Entries.Where(entry => document.Find(entry.Section, entry.Key) == null).ToList();
            if (missing.Count > 0)
            {
                string entries = String.Join("\r\n", missing.Take(8).Select(EntryName));
                if (missing.Count > 8)
                    entries += "\r\n…and " + (missing.Count - 8) + " more.";
                throw new InvalidDataException(Name + " is missing " + missing.Count + " required " +
                    (missing.Count == 1 ? "option.\r\n\r\n" : "options.\r\n\r\n") + entries);
            }

            foreach (IniEntry expected in Defaults.Entries)
            {
                string error = ValueError(expected, document.Find(expected.Section, expected.Key).Value);
                if (error != null)
                    throw new InvalidDataException(Name + "\r\n" + EntryName(expected) + " " + error);
            }

            if (IsSliderFile)
            {
                var sections = new HashSet<string>(Defaults.Entries.Select(entry => entry.Section), StringComparer.OrdinalIgnoreCase);
                IniEntry unexpected = document.Entries.FirstOrDefault(entry => sections.Contains(entry.Section) &&
                    Defaults.Find(entry.Section, entry.Key) == null && !IsRetiredSlider(entry));
                if (unexpected != null)
                    throw new InvalidDataException(Name + " has an unknown slider.\r\n" + EntryName(unexpected));
                return;
            }

            float full = BallLengthCutoff(document, "CpuBallLengthFull");
            float good = BallLengthCutoff(document, "CpuBallLengthGood");
            float shortLength = BallLengthCutoff(document, "CpuBallLengthShort");
            if (!(full > good && good > shortLength))
                throw new InvalidDataException(Name + "\r\nBall lengths must satisfy 0 ≤ Full < Good < Short ≤ 10.06 metres.");
        }

        private static string EntryName(IniEntry entry)
        {
            return "[" + entry.Section + "] " + entry.Key;
        }

        private static float BallLengthCutoff(IniDocument document, string key)
        {
            double metres = Double.Parse(document.Find("Gameplay", key).Value, CultureInfo.InvariantCulture);
            return (float)(10.06 - metres);
        }

        private static bool IsRetiredSlider(IniEntry entry)
        {
            return entry.Section.Equals("Batting", StringComparison.OrdinalIgnoreCase) &&
                entry.Key.Equals("ContactPowerBoost", StringComparison.OrdinalIgnoreCase);
        }

        public static void SavePair(IniFile sliders, Dictionary<IniEntry, string> sliderChanges,
            IniFile settings, Dictionary<IniEntry, string> settingChanges)
        {
            IniDocument updatedSliders, updatedSettings;
            using (StagedWrite first = sliders.PrepareSave(sliderChanges, out updatedSliders))
            using (StagedWrite second = settings.PrepareSave(settingChanges, out updatedSettings))
            {
                first.Commit(true);
                try
                {
                    second.Commit(false);
                }
                catch (Exception error)
                {
                    first.RestoreAfterFailedSave(error);
                    throw;
                }

                sliders.loaded = updatedSliders;
                settings.loaded = updatedSettings;
            }
        }

        private StagedWrite PrepareSave(Dictionary<IniEntry, string> changes, out IniDocument updated)
        {
            IniDocument current = ReadDisk();
            IniDocument source = current ?? loaded;
            Validate(source);
            updated = changes.Count > 0 ? source.WithValues(changes) : source;
            Validate(updated);
            return new StagedWrite(path, updated.ToBytes(), current != null);
        }

        private IniDocument ReadDisk()
        {
            try
            {
                using (var stream = new FileStream(path, FileMode.Open, FileAccess.Read,
                    FileShare.ReadWrite | FileShare.Delete))
                    return IniDocument.FromBytes(ReadAll(stream));
            }
            catch (FileNotFoundException)
            {
                return null;
            }
            catch (InvalidDataException error)
            {
                throw new InvalidDataException(Name + "\r\n" + error.Message, error);
            }
        }

        private sealed class StagedWrite : IDisposable
        {
            private readonly string path;
            private readonly string staged;
            private readonly bool replace;
            private string backup;

            public StagedWrite(string path, byte[] bytes, bool replace)
            {
                this.path = path;
                this.replace = replace;
                staged = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
                try
                {
                    using (var stream = new FileStream(staged, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                    {
                        stream.Write(bytes, 0, bytes.Length);
                        stream.Flush(true);
                    }
                }
                catch
                {
                    Dispose();
                    throw;
                }
            }

            public void Commit(bool keepBackup)
            {
                if (replace)
                {
                    backup = keepBackup ? staged + ".bak" : null;
                    File.Replace(staged, path, backup);
                }
                else
                    File.Move(staged, path);
            }

            public void RestoreAfterFailedSave(Exception saveError)
            {
                try
                {
                    if (replace)
                        File.Replace(backup, path, null);
                    else
                        File.Delete(path);
                }
                catch (IOException restoreError)
                {
                    ReportRestoreFailure(saveError, restoreError);
                }
                catch (UnauthorizedAccessException restoreError)
                {
                    ReportRestoreFailure(saveError, restoreError);
                }
            }

            private void ReportRestoreFailure(Exception saveError, Exception restoreError)
            {
                string backupMessage = backup == null ? String.Empty : "\r\nThe original file is backed up at " + backup;
                backup = null;
                throw new IOException(saveError.Message + "\r\n\r\nCould not restore " + Path.GetFileName(path) +
                    ". " + restoreError.Message + backupMessage, saveError);
            }

            public void Dispose()
            {
                DeleteStagedFile(staged);
                if (backup != null)
                    DeleteStagedFile(backup);
            }

            private static void DeleteStagedFile(string file)
            {
                try { File.Delete(file); }
                catch (IOException) { }
                catch (UnauthorizedAccessException) { }
            }
        }

        private static byte[] ReadAll(Stream stream)
        {
            using (var buffer = new MemoryStream())
            {
                stream.CopyTo(buffer);
                return buffer.ToArray();
            }
        }
    }
}
