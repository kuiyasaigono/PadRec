// SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Drawing;
using System.Windows.Forms;

internal sealed class SetupWindow : Form {
    readonly ComboBox cards=new ComboBox();
    readonly Button refresh=new Button(),apply=new Button();
    readonly TextBox preview=new TextBox();
    Installer.Plan plan;
    SetupWindow() {
        Text="PadRec 0.11.0  |  Wii U SDカード設定";
        Font=new Font("Meiryo UI",10f);
        StartPosition=FormStartPosition.CenterScreen;
        ClientSize=new Size(690,495);
        MinimumSize=new Size(630,470);
        var layout=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=5,Padding=new Padding(15)};
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
        foreach(int h in new[]{42,40,0,55,52}) layout.RowStyles.Add(new RowStyle(h==0 ? SizeType.Percent : SizeType.Absolute,h==0?100:h));
        layout.Controls.Add(new Label{Text="対象のSDカードを選び、変更内容を確認してください。",Font=new Font(Font,FontStyle.Bold),
            Dock=DockStyle.Fill,TextAlign=ContentAlignment.MiddleLeft},0,0);
        var choices=new FlowLayoutPanel{Dock=DockStyle.Fill,WrapContents=false};
        cards.DropDownStyle=ComboBoxStyle.DropDownList; cards.Width=150;
        refresh.Text="再読み込み"; refresh.Size=new Size(120,28);
        cards.SelectedIndexChanged+=delegate { ShowCard(); };
        refresh.Click+=delegate { LoadCards(); };
        choices.Controls.Add(cards); choices.Controls.Add(refresh);
        layout.Controls.Add(choices,0,1);
        preview.ReadOnly=true; preview.Multiline=true; preview.Dock=DockStyle.Fill; preview.BackColor=Color.White;
        preview.ScrollBars=ScrollBars.Both; preview.WordWrap=false;
        layout.Controls.Add(preview,0,2);
        layout.Controls.Add(new Label{Text="旧版のPadRecとPadLinkはSDカード内の別フォルダーに退避します。\r\n完了表示が出るまでカードを抜かないでください。",
            Dock=DockStyle.Fill,TextAlign=ContentAlignment.MiddleLeft},0,3);
        apply.Dock=DockStyle.Fill; apply.Text="この内容で PadRec を導入する"; apply.Enabled=false;
        apply.Click+=delegate { ApplyNow(); };
        layout.Controls.Add(apply,0,4);
        Controls.Add(layout);
        Shown+=delegate { LoadCards(); };
    }
    void LoadCards() {
        plan=null; apply.Enabled=false; cards.Items.Clear();
        foreach(string root in Installer.Drives()) cards.Items.Add(root);
        cards.SelectedIndex=-1;
        preview.Text=cards.Items.Count>0 ? "上の一覧から対象カードを選択してください。" :
          "対象となるSDカードが見つかりません。\r\n\r\nZIPをPC上に展開してから実行してください。\r\nFAT32形式でAroma導入済みのSDカードを接続し、再読み込みしてください。";
    }
    void ShowCard() {
        plan=null; apply.Enabled=false;
        if(cards.SelectedIndex<0) return;
        try {
            plan=Installer.Preview((string)cards.SelectedItem);
            preview.Text=plan.Describe(); apply.Enabled=plan.Changed;
        } catch(Exception e) { preview.Text="確認できません。\r\n"+e.Message; }
    }
    void ApplyNow() {
        if(plan==null || !plan.Changed || !apply.Enabled) return;
        apply.Enabled=false; UseWaitCursor=true;
        try {
            Installer.Apply(plan);
            preview.Text="導入完了　ファイルの読み戻し確認済み\r\n\r\n"+plan.Describe()+
                "\r\nこの画面を閉じ、SDカードを安全に取り外してください。";
            preview.SelectionStart=0; preview.ScrollToCaret();
        } catch(Exception e) {
            preview.Text="導入できませんでした。\r\n"+e.Message;
            MessageBox.Show(this,preview.Text,"PadRec",MessageBoxButtons.OK,MessageBoxIcon.Warning);
        } finally { plan=null; UseWaitCursor=false; }
    }
    [STAThread] static void Main() {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new SetupWindow());
    }
}

