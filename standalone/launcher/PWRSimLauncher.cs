using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows.Forms;

namespace PWRSimLauncher
{
    public class LauncherForm : Form
    {
        private const string Repo = "CaedmonCrosby/pwr-plant-sim";
        private const string ReleaseTag = "standalone-latest";
        private const string BaseReleaseUrl = "https://github.com/" + Repo + "/releases/download/" + ReleaseTag + "/";
        private const string ManifestUrl = BaseReleaseUrl + "standalone-manifest.json";

        private readonly string InstallRoot;
        private readonly string GameDir;
        private readonly string VersionFile;
        private readonly string TempDir;
        private readonly string PrereqMarker;

        private Label lblStatus;
        private Label lblDetail;
        private Label lblVersion;
        private ProgressBar progressBar;
        private Button btnPlay;
        private Button btnShortcut;
        private CheckBox chkAutoLaunch;
        private bool isBusy = false;

        public LauncherForm()
        {
            ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls12 | (SecurityProtocolType)3072;

            InstallRoot = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "PWRPlantSimulator");
            GameDir = Path.Combine(InstallRoot, "Windows");
            VersionFile = Path.Combine(InstallRoot, "version.json");
            TempDir = Path.Combine(InstallRoot, "_update_tmp");
            PrereqMarker = Path.Combine(InstallRoot, ".prereqs_checked");

            Text = "PWR Plant Simulator — San Onofre";
            Size = new Size(560, 355);
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Color.FromArgb(11, 18, 26);
            ForeColor = Color.FromArgb(232, 241, 248);
            Font = new Font("Segoe UI", 9.5f, FontStyle.Regular);

            BuildUI();
            Shown += async (s, e) => await CheckAndUpdateAsync(autoLaunchIfReady: true);
        }

        private void BuildUI()
        {
            var header = new Panel
            {
                Dock = DockStyle.Top,
                Height = 86,
                BackColor = Color.FromArgb(15, 27, 40),
                Padding = new Padding(22, 16, 22, 12)
            };
            header.Paint += (s, e) =>
            {
                using (var pen = new Pen(Color.FromArgb(28, 196, 134), 2))
                    e.Graphics.DrawLine(pen, 0, header.Height - 1, header.Width, header.Height - 1);
            };

            var lblTitle = new Label
            {
                Text = "PWR PLANT SIMULATOR",
                Font = new Font("Segoe UI", 16f, FontStyle.Bold),
                ForeColor = Color.White,
                AutoSize = true,
                Location = new Point(22, 14)
            };
            var lblSub = new Label
            {
                Text = "SAN ONOFRE NUCLEAR GENERATING STATION  •  WINDOWS & MAC CROSS-PLAY",
                Font = new Font("Segoe UI", 8.2f, FontStyle.Bold),
                ForeColor = Color.FromArgb(62, 212, 152),
                AutoSize = true,
                Location = new Point(23, 46)
            };
            lblVersion = new Label
            {
                Text = "Checking latest build...",
                Font = new Font("Segoe UI", 8.2f),
                ForeColor = Color.FromArgb(148, 174, 198),
                AutoSize = true,
                Location = new Point(23, 64)
            };
            header.Controls.Add(lblTitle);
            header.Controls.Add(lblSub);
            header.Controls.Add(lblVersion);
            Controls.Add(header);

            lblStatus = new Label
            {
                Text = "Connecting to GitHub Releases...",
                Font = new Font("Segoe UI", 10.5f, FontStyle.Bold),
                ForeColor = Color.FromArgb(236, 245, 252),
                Location = new Point(24, 108),
                Size = new Size(500, 24)
            };
            Controls.Add(lblStatus);

            lblDetail = new Label
            {
                Text = "Install folder: " + InstallRoot,
                Font = new Font("Segoe UI", 8.5f),
                ForeColor = Color.FromArgb(150, 176, 198),
                Location = new Point(24, 134),
                Size = new Size(500, 38)
            };
            Controls.Add(lblDetail);

            progressBar = new ProgressBar
            {
                Location = new Point(24, 180),
                Size = new Size(496, 24),
                Style = ProgressBarStyle.Continuous,
                Minimum = 0,
                Maximum = 100
            };
            Controls.Add(progressBar);

            chkAutoLaunch = new CheckBox
            {
                Text = "Launch automatically when up to date",
                Checked = true,
                AutoSize = true,
                ForeColor = Color.FromArgb(170, 194, 214),
                Location = new Point(24, 218)
            };
            Controls.Add(chkAutoLaunch);

            btnPlay = new Button
            {
                Text = "INSTALL & PLAY",
                Font = new Font("Segoe UI", 11f, FontStyle.Bold),
                BackColor = Color.FromArgb(16, 152, 98),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Location = new Point(24, 254),
                Size = new Size(310, 44),
                Enabled = false,
                Cursor = Cursors.Hand
            };
            btnPlay.FlatAppearance.BorderSize = 0;
            btnPlay.Click += async (s, e) => await CheckAndUpdateAsync(autoLaunchIfReady: true, forceLaunch: true);
            Controls.Add(btnPlay);

            btnShortcut = new Button
            {
                Text = "CREATE DESKTOP SHORTCUT",
                Font = new Font("Segoe UI", 8.5f, FontStyle.Bold),
                BackColor = Color.FromArgb(24, 42, 60),
                ForeColor = Color.FromArgb(215, 232, 245),
                FlatStyle = FlatStyle.Flat,
                Location = new Point(346, 254),
                Size = new Size(174, 44),
                Cursor = Cursors.Hand
            };
            btnShortcut.FlatAppearance.BorderColor = Color.FromArgb(50, 82, 112);
            btnShortcut.Click += (s, e) =>
            {
                try
                {
                    CreateDesktopShortcut(showToast: true);
                }
                catch (Exception ex)
                {
                    MessageBox.Show("Could not create shortcut: " + ex.Message, "PWR Plant Simulator", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            };
            Controls.Add(btnShortcut);
        }

        private void SetUi(string status, string detail, int pct = -1)
        {
            if (InvokeRequired)
            {
                BeginInvoke((Action)(() => SetUi(status, detail, pct)));
                return;
            }
            if (status != null) lblStatus.Text = status;
            if (detail != null) lblDetail.Text = detail;
            if (pct >= 0) progressBar.Value = Math.Max(0, Math.Min(100, pct));
        }

        private string GameExePath()
        {
            return Path.Combine(GameDir, "PWRControlRoom.exe");
        }

        private async Task CheckAndUpdateAsync(bool autoLaunchIfReady, bool forceLaunch = false)
        {
            if (isBusy) return;
            isBusy = true;
            btnPlay.Enabled = false;

            try
            {
                Directory.CreateDirectory(InstallRoot);
                EnsureSelfInstalled();

                SetUi("Checking for updates...", "Querying GitHub standalone-latest manifest...", 5);
                var ser = new JavaScriptSerializer { MaxJsonLength = 10 * 1024 * 1024 };

                Dictionary<string, object> localState = LoadLocalState(ser);
                Dictionary<string, object> localPkgs = localState.ContainsKey("packages") && localState["packages"] is Dictionary<string, object>
                    ? (Dictionary<string, object>)localState["packages"]
                    : new Dictionary<string, object>();

                Dictionary<string, object> manifest = null;
                try
                {
                    using (var wc = new WebClient())
                    {
                        wc.Headers.Add("User-Agent", "PWRSimLauncher/1.0");
                        string raw = await wc.DownloadStringTaskAsync(ManifestUrl);
                        if (raw.Length > 0 && raw[0] == '\uFEFF') raw = raw.Substring(1);
                        manifest = ser.Deserialize<Dictionary<string, object>>(raw);
                    }
                }
                catch (Exception netEx)
                {
                    if (File.Exists(GameExePath()))
                    {
                        SetUi("Offline mode — launching installed build", netEx.Message, 100);
                        btnPlay.Text = "PLAY OFFLINE";
                        btnPlay.Enabled = true;
                        if (autoLaunchIfReady && (chkAutoLaunch.Checked || forceLaunch)) LaunchGame();
                        return;
                    }
                    throw new Exception("Could not reach GitHub Releases (" + netEx.Message + "). Check your internet connection.");
                }

                string relVer = manifest.ContainsKey("release_version") ? Convert.ToString(manifest["release_version"]) : "";
                string commit = manifest.ContainsKey("commit") ? Convert.ToString(manifest["commit"]) : "latest";
                string notes = manifest.ContainsKey("notes") ? Convert.ToString(manifest["notes"]) : "";
                string verLabel = string.IsNullOrEmpty(relVer) ? commit : (relVer + " (" + commit + ")");
                BeginInvoke((Action)(() => lblVersion.Text = "Latest release: " + verLabel + (string.IsNullOrEmpty(notes) ? "" : "  —  " + notes)));

                var pkgsObj = manifest.ContainsKey("packages") ? manifest["packages"] as object[] : null;
                if (pkgsObj == null || pkgsObj.Length == 0)
                    throw new Exception("Release manifest contained no Windows packages.");

                var needed = new List<Dictionary<string, object>>();
                bool exeExists = File.Exists(GameExePath());
                foreach (object item in pkgsObj)
                {
                    var pkg = item as Dictionary<string, object>;
                    if (pkg == null) continue;
                    string name = Convert.ToString(pkg["name"]);
                    string sha = Convert.ToString(pkg["sha256"]).ToLowerInvariant();
                    string installedSha = localPkgs.ContainsKey(name) ? Convert.ToString(localPkgs[name]).ToLowerInvariant() : "";
                    if (!exeExists || installedSha != sha)
                    {
                        needed.Add(pkg);
                    }
                }

                if (needed.Count > 0)
                {
                    long totalBytes = 0;
                    foreach (var p in needed) totalBytes += Convert.ToInt64(p["size"]);
                    double totalMB = totalBytes / (1024.0 * 1024.0);

                    SetUi(string.Format("Downloading update ({0:0.0} MB)...", totalMB),
                        "Only changed packages are downloaded. First install is ~990 MB.", 8);

                    Directory.CreateDirectory(TempDir);
                    Directory.CreateDirectory(GameDir);
                    KillRunningGame();

                    int idx = 0;
                    foreach (var pkg in needed)
                    {
                        idx++;
                        string name = Convert.ToString(pkg["name"]);
                        string file = Convert.ToString(pkg["file"]);
                        string sha = Convert.ToString(pkg["sha256"]).ToLowerInvariant();
                        long size = Convert.ToInt64(pkg["size"]);
                        string cleanDir = pkg.ContainsKey("clean_dir") ? Convert.ToString(pkg["clean_dir"]) : "";
                        string zipPath = Path.Combine(TempDir, file);

                        SetUi(string.Format("Downloading {0} ({1}/{2})...", file, idx, needed.Count),
                            string.Format("{0:0.0} MB  •  GitHub CDN", size / (1024.0 * 1024.0)));

                        await DownloadFileWithProgressAsync(BaseReleaseUrl + file, zipPath, file, idx, needed.Count);

                        SetUi("Verifying integrity (SHA256)...", file, 92);
                        string actualSha = await Task.Run(() => ComputeSha256(zipPath));
                        if (!string.Equals(actualSha, sha, StringComparison.OrdinalIgnoreCase))
                        {
                            try { File.Delete(zipPath); } catch { }
                            throw new Exception("Checksum mismatch on " + file + ". Please click Install & Play to retry.");
                        }

                        if (!string.IsNullOrEmpty(cleanDir))
                        {
                            string targetClean = Path.Combine(GameDir, cleanDir);
                            if (Directory.Exists(targetClean))
                            {
                                SetUi("Cleaning old files...", cleanDir, 94);
                                await Task.Run(() => Directory.Delete(targetClean, true));
                            }
                        }

                        SetUi("Extracting " + file + "...", "Almost ready...", 96);
                        await Task.Run(() => ExtractZipFast(zipPath, GameDir));
                        try { File.Delete(zipPath); } catch { }
                        localPkgs[name] = sha;
                    }

                    try { Directory.Delete(TempDir, true); } catch { }
                    localState["commit"] = commit;
                    localState["built_at"] = manifest.ContainsKey("built_at") ? manifest["built_at"] : "";
                    localState["packages"] = localPkgs;
                    File.WriteAllText(VersionFile, ser.Serialize(localState), new UTF8Encoding(false));

                    // Auto-create desktop shortcut on first install
                    try { CreateDesktopShortcut(showToast: false); } catch { }
                }

                await EnsurePrereqsAsync();

                SetUi("Ready to Play! (" + verLabel + ")",
                    "Multiplayer: click MULTIPLAYER in-game to Host Online or Join anyone worldwide!", 100);
                btnPlay.Text = "PLAY PWR SIMULATOR";
                btnPlay.Enabled = true;

                if (autoLaunchIfReady && (chkAutoLaunch.Checked || forceLaunch))
                {
                    LaunchGame();
                }
            }
            catch (Exception ex)
            {
                SetUi("Update failed", ex.Message, 0);
                btnPlay.Text = "RETRY";
                btnPlay.Enabled = true;
            }
            finally
            {
                isBusy = false;
            }
        }

        private void EnsureSelfInstalled()
        {
            try
            {
                string currentExe = Process.GetCurrentProcess().MainModule.FileName;
                string installedExe = Path.Combine(InstallRoot, "PWRSim-Launcher.exe");
                if (!string.Equals(Path.GetFullPath(currentExe), Path.GetFullPath(installedExe), StringComparison.OrdinalIgnoreCase))
                {
                    File.Copy(currentExe, installedExe, true);
                }
            }
            catch { }
        }

        private void CreateDesktopShortcut(bool showToast)
        {
            string installedExe = Path.Combine(InstallRoot, "PWRSim-Launcher.exe");
            string targetExe = File.Exists(installedExe) ? installedExe : Process.GetCurrentProcess().MainModule.FileName;
            string desktop = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
            string lnkPath = Path.Combine(desktop, "PWR Plant Simulator.lnk");

            string ps = "$s=(New-Object -COM WScript.Shell).CreateShortcut('" + lnkPath.Replace("'", "''") + "');" +
                        "$s.TargetPath='" + targetExe.Replace("'", "''") + "';" +
                        "$s.WorkingDirectory='" + InstallRoot.Replace("'", "''") + "';" +
                        "$s.Description='PWR Plant Simulator (San Onofre) — Auto-Updating Launcher';" +
                        "$s.Save();";
            var psi = new ProcessStartInfo("powershell.exe", "-NoProfile -ExecutionPolicy Bypass -Command \"" + ps + "\"")
            {
                CreateNoWindow = true,
                UseShellExecute = false
            };
            using (var p = Process.Start(psi)) p.WaitForExit(8000);
            if (showToast)
            {
                MessageBox.Show("Desktop shortcut 'PWR Plant Simulator' created!", "PWR Plant Simulator", MessageBoxButtons.OK, MessageBoxIcon.Information);
            }
        }

        private async Task DownloadFileWithProgressAsync(string url, string destPath, string label, int idx, int totalCount)
        {
            var tcs = new TaskCompletionSource<bool>();
            using (var wc = new WebClient())
            {
                wc.Headers.Add("User-Agent", "PWRSimLauncher/1.0");
                var sw = Stopwatch.StartNew();
                long lastReportMs = 0;
                wc.DownloadProgressChanged += (s, e) =>
                {
                    if (sw.ElapsedMilliseconds - lastReportMs < 120 && e.ProgressPercentage < 100) return;
                    lastReportMs = sw.ElapsedMilliseconds;
                    double rxMB = e.BytesReceived / (1024.0 * 1024.0);
                    double totMB = e.TotalBytesToReceive > 0 ? e.TotalBytesToReceive / (1024.0 * 1024.0) : 0;
                    double mbps = sw.Elapsed.TotalSeconds > 0.2 ? rxMB / sw.Elapsed.TotalSeconds : 0;
                    SetUi(string.Format("Downloading {0} ({1}/{2})  —  {3}%", label, idx, totalCount, e.ProgressPercentage),
                        string.Format("{0:0.1} / {1:0.1} MB  ({2:0.1} MB/s)", rxMB, totMB, mbps),
                        Math.Min(90, Math.Max(8, e.ProgressPercentage)));
                };
                wc.DownloadFileCompleted += (s, e) =>
                {
                    if (e.Error != null) tcs.TrySetException(e.Error);
                    else if (e.Cancelled) tcs.TrySetCanceled();
                    else tcs.TrySetResult(true);
                };
                wc.DownloadFileAsync(new Uri(url), destPath);
                await tcs.Task;
            }
        }

        private static string ComputeSha256(string filePath)
        {
            using (var sha = SHA256.Create())
            using (var fs = File.OpenRead(filePath))
            {
                byte[] hash = sha.ComputeHash(fs);
                var sb = new StringBuilder(hash.Length * 2);
                foreach (byte b in hash) sb.Append(b.ToString("x2"));
                return sb.ToString();
            }
        }

        private static void ExtractZipFast(string zipPath, string destDir)
        {
            try
            {
                var psi = new ProcessStartInfo("tar.exe", string.Format("-xf \"{0}\" -C \"{1}\"", zipPath, destDir))
                {
                    CreateNoWindow = true,
                    UseShellExecute = false
                };
                using (var p = Process.Start(psi))
                {
                    p.WaitForExit();
                    if (p.ExitCode == 0) return;
                }
            }
            catch { }

            using (var archive = ZipFile.OpenRead(zipPath))
            {
                foreach (var entry in archive.Entries)
                {
                    string outPath = Path.Combine(destDir, entry.FullName.Replace('/', Path.DirectorySeparatorChar));
                    if (string.IsNullOrEmpty(entry.Name))
                    {
                        Directory.CreateDirectory(outPath);
                    }
                    else
                    {
                        Directory.CreateDirectory(Path.GetDirectoryName(outPath));
                        entry.ExtractToFile(outPath, true);
                    }
                }
            }
        }

        private async Task EnsurePrereqsAsync()
        {
            if (File.Exists(PrereqMarker)) return;
            string prereqExe = Path.Combine(GameDir, @"Engine\Extras\Redist\en-us\UEPrereqSetup_x64.exe");
            if (File.Exists(prereqExe))
            {
                // Skip if VC++ x64 runtime already present
                bool hasVc = false;
                try
                {
                    using (var key = Microsoft.Win32.Registry.LocalMachine.OpenSubKey(@"SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64"))
                    {
                        if (key != null && Convert.ToInt32(key.GetValue("Installed", 0)) == 1) hasVc = true;
                    }
                }
                catch { }

                if (!hasVc)
                {
                    SetUi("Installing Windows game prerequisites (one-time)...", "This only runs once on a new PC.", 98);
                    await Task.Run(() =>
                    {
                        var p = Process.Start(new ProcessStartInfo(prereqExe, "/install /passive /norestart") { UseShellExecute = true });
                        if (p != null) p.WaitForExit();
                    });
                }
            }
            File.WriteAllText(PrereqMarker, DateTime.UtcNow.ToString("o"));
        }

        private static void KillRunningGame()
        {
            foreach (var p in Process.GetProcessesByName("PWRControlRoom"))
            {
                try { p.Kill(); } catch { }
            }
        }

        private Dictionary<string, object> LoadLocalState(JavaScriptSerializer ser)
        {
            if (File.Exists(VersionFile))
            {
                try
                {
                    var obj = ser.Deserialize<Dictionary<string, object>>(File.ReadAllText(VersionFile));
                    if (obj != null) return obj;
                }
                catch { }
            }
            return new Dictionary<string, object> { { "packages", new Dictionary<string, object>() } };
        }

        private void LaunchGame()
        {
            string exe = GameExePath();
            if (!File.Exists(exe))
            {
                MessageBox.Show("Game executable not found at " + exe, "PWR Plant Simulator", MessageBoxButtons.OK, MessageBoxIcon.Error);
                return;
            }
            Process.Start(new ProcessStartInfo(exe, "-windowed -ResX=1600 -ResY=900")
            {
                WorkingDirectory = GameDir,
                UseShellExecute = true
            });
            Close();
        }

        [STAThread]
        public static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new LauncherForm());
        }
    }
}
