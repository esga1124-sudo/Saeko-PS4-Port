using System;
using System.Diagnostics;
using System.IO;
using System.Threading.Tasks;
using System.Windows.Forms;

class SaekoBuilderForm : Form {
    private Button btnSelect;
    private Label lblStatus;
    private ProgressBar progressBar;

    public SaekoBuilderForm() {
        this.Text = "SAEKO PS4 PKG Builder";
        this.Size = new System.Drawing.Size(450, 215);
        this.FormBorderStyle = FormBorderStyle.FixedDialog;
        this.MaximizeBox = false;
        this.StartPosition = FormStartPosition.CenterScreen;

        Label lblTitle = new Label() {
            Text = "SAEKO: Giantess Dating Sim - PS4 Builder",
            Font = new System.Drawing.Font("Segoe UI", 11, System.Drawing.FontStyle.Bold),
            AutoSize = true,
            Location = new System.Drawing.Point(55, 15)
        };

        Label lblDesc = new Label() {
            Text = "Select your original PC game folder (containing saeko_win64.exe)\nto build and validate the PS4 .pkg using SaekoPS4.gp4.",
            AutoSize = true,
            Location = new System.Drawing.Point(35, 45)
        };

        btnSelect = new Button() {
            Text = "Select Game Folder & Build .PKG",
            Font = new System.Drawing.Font("Segoe UI", 9, System.Drawing.FontStyle.Bold),
            Size = new System.Drawing.Size(250, 35),
            Location = new System.Drawing.Point(95, 88)
        };
        btnSelect.Click += BtnSelect_Click;

        progressBar = new ProgressBar() {
            Style = ProgressBarStyle.Marquee,
            Size = new System.Drawing.Size(370, 18),
            Location = new System.Drawing.Point(35, 132),
            Visible = false
        };

        lblStatus = new Label() {
            Text = "Waiting for folder selection...",
            AutoSize = true,
            Location = new System.Drawing.Point(35, 155)
        };

        this.Controls.Add(lblTitle);
        this.Controls.Add(lblDesc);
        this.Controls.Add(btnSelect);
        this.Controls.Add(progressBar);
        this.Controls.Add(lblStatus);
    }

    private async void BtnSelect_Click(object sender, EventArgs e) {
        using (FolderBrowserDialog fbd = new FolderBrowserDialog()) {
            fbd.Description = "Select the folder containing saeko_win64.exe";
            if (fbd.ShowDialog() != DialogResult.OK) return;

            string gameDir = fbd.SelectedPath;
            string saekoExe = Path.Combine(gameDir, "saeko_win64.exe");

            if (!File.Exists(saekoExe)) {
                MessageBox.Show(
                    "Could not find 'saeko_win64.exe' in the selected folder.",
                    "File Not Found",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Error
                );
                return;
            }

            btnSelect.Enabled = false;
            progressBar.Visible = true;
            UpdateStatus("Validating builder files...");

            try {
                string resultSummary = await Task.Run(() => BuildAndValidatePackage(gameDir));
                UpdateStatus("PKG built and validated!");
                MessageBox.Show(
                    resultSummary,
                    "Completed",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Information
                );
            } catch (Exception ex) {
                UpdateStatus("Error during build process.");
                MessageBox.Show(
                    "An error occurred:\n" + ex.Message,
                    "Build Error",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Error
                );
            } finally {
                progressBar.Visible = false;
                btnSelect.Enabled = true;
            }
        }
    }

    private void UpdateStatus(string text) {
        if (this.InvokeRequired) {
            this.Invoke(new Action<string>(UpdateStatus), text);
        } else {
            lblStatus.Text = text;
        }
    }

    private string BuildAndValidatePackage(string gameDir) {
        string baseDir = AppDomain.CurrentDomain.BaseDirectory;
        string templateDir = Path.Combine(baseDir, "template");
        string assetsDir = Path.Combine(templateDir, "assets");
        string ebootFile = Path.Combine(templateDir, "eboot.bin");
        string pkgTool = Path.Combine(baseDir, "tools", "PkgTool.Core.exe");
        string workDir = Path.Combine(baseDir, "build_temp");
        string outDir = Path.Combine(baseDir, "out");

        if (!File.Exists(pkgTool))
            throw new FileNotFoundException("Missing PkgTool.Core.exe.", pkgTool);

        if (!Directory.Exists(assetsDir))
            throw new DirectoryNotFoundException("Missing 'assets' folder inside template.");

        if (!File.Exists(ebootFile))
            throw new FileNotFoundException("Missing 'eboot.bin' inside template.", ebootFile);

        string gp4File = FindRootGp4(baseDir);
        if (gp4File == null) {
            throw new FileNotFoundException(
                "No se encontro ningun archivo .gp4 en la raiz del builder (" + baseDir + ")."
            );
        }

        UpdateStatus("1/4 Preparing build workspace...");
        if (Directory.Exists(workDir)) Directory.Delete(workDir, true);
        CopyDirectory(templateDir, workDir);

        string dataDir = Path.Combine(workDir, "game_pc");
        Directory.CreateDirectory(dataDir);
        File.Copy(Path.Combine(gameDir, "saeko_win64.exe"), Path.Combine(dataDir, "saeko_win64.exe"), true);

        Directory.CreateDirectory(outDir);

        UpdateStatus("2/4 Building .PKG with " + Path.GetFileName(gp4File) + "...");
        RunProcess(pkgTool, "pkg_build \"" + gp4File + "\" \"" + outDir + "\"");

        string[] pkgs = Directory.GetFiles(outDir, "*.pkg", SearchOption.TopDirectoryOnly);
        if (pkgs.Length == 0)
            throw new FileNotFoundException("pkg_build finished without generating a .pkg in out\\.", outDir);

        string pkgPath = pkgs[0];

        UpdateStatus("3/4 Validating " + Path.GetFileName(pkgPath) + "...");
        RunProcess(pkgTool, "pkg_validate \"" + pkgPath + "\"");

        UpdateStatus("4/4 Done.");
        return "Build and validation finished.\nPKG:\n" + pkgPath;
    }

    private string FindRootGp4(string baseDir) {
        string[] preferred = {
            Path.Combine(baseDir, "SaekoPS4.gp4"),
            Path.Combine(baseDir, "saeko.gp4"),
            Path.Combine(baseDir, "project.gp4")
        };

        foreach (string path in preferred) {
            if (File.Exists(path)) return path;
        }

        string[] anyGp4 = Directory.GetFiles(baseDir, "*.gp4", SearchOption.TopDirectoryOnly);
        return anyGp4.Length > 0 ? anyGp4[0] : null;
    }

    private void RunProcess(string exe, string args) {
        if (!File.Exists(exe))
            throw new FileNotFoundException("Executable not found.", exe);

        ProcessStartInfo psi = new ProcessStartInfo(exe, args) {
            WorkingDirectory = AppDomain.CurrentDomain.BaseDirectory,
            CreateNoWindow = true,
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true
        };

        using (Process p = Process.Start(psi)) {
            if (p == null)
                throw new Exception("Failed to start process: " + exe);

            string stdout = p.StandardOutput.ReadToEnd();
            string stderr = p.StandardError.ReadToEnd();
            p.WaitForExit();

            if (p.ExitCode != 0) {
                string details = string.IsNullOrWhiteSpace(stderr) ? stdout : stderr;
                throw new Exception(
                    "Failed: " + Path.GetFileName(exe) +
                    " (ExitCode " + p.ExitCode + ")" +
                    (string.IsNullOrWhiteSpace(details) ? "" : "\n" + details.Trim())
                );
            }
        }
    }

    private void CopyDirectory(string sourceDir, string destDir) {
        Directory.CreateDirectory(destDir);
        foreach (string file in Directory.GetFiles(sourceDir)) {
            File.Copy(file, Path.Combine(destDir, Path.GetFileName(file)), true);
        }
        foreach (string dir in Directory.GetDirectories(sourceDir)) {
            CopyDirectory(dir, Path.Combine(destDir, Path.GetFileName(dir)));
        }
    }

    [STAThread]
    static void Main() {
        Application.EnableVisualStyles();
        Application.Run(new SaekoBuilderForm());
    }
}

