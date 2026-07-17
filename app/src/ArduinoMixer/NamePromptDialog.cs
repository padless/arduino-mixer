using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Animation;
using ArduinoMixer.ViewModels;

namespace ArduinoMixer;

public sealed class NamePromptDialog : Window
{
    private static readonly Color NormalBorder = Color.FromRgb(0x24, 0x2A, 0x36);
    private static readonly Color ErrorBorder = Color.FromRgb(0xE0, 0x50, 0x50);
    private static readonly Color CounterNormal = Color.FromRgb(0x48, 0x4E, 0x5C);
    private static readonly Color ErrorTextColor = Color.FromRgb(0xE0, 0x50, 0x50);
    private const int SoftMaxLength = PresetsViewModel.MaxPresetNameLength + 30;

    public string ResultName { get; private set; } = "";

    public NamePromptDialog(string title, string defaultName)
    {
        Title = title;
        Width = 360;
        Height = 210;
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        ResizeMode = ResizeMode.NoResize;
        WindowStyle = WindowStyle.None;
        AllowsTransparency = true;
        Background = Brushes.Transparent;
        ShowInTaskbar = false;

        var root = new Border
        {
            Background = new SolidColorBrush(Color.FromRgb(0x0F, 0x13, 0x1B)),
            BorderBrush = new SolidColorBrush(Color.FromRgb(0x00, 0xC8, 0xFF)),
            BorderThickness = new Thickness(1),
            CornerRadius = new CornerRadius(10),
            Padding = new Thickness(16),
            Margin = new Thickness(8)
        };
        root.Effect = new System.Windows.Media.Effects.DropShadowEffect
        {
            BlurRadius = 20,
            ShadowDepth = 6,
            Opacity = 0.55
        };

        var panel = new StackPanel();
        panel.Children.Add(new TextBlock
        {
            Text = title,
            Foreground = new SolidColorBrush(Color.FromRgb(0xE8, 0xEB, 0xF2)),
            FontSize = 14,
            FontWeight = FontWeights.SemiBold,
            Margin = new Thickness(0, 0, 0, 6)
        });

        var counterBrush = new SolidColorBrush(CounterNormal);
        var counter = new TextBlock
        {
            FontSize = 11,
            Foreground = counterBrush,
            HorizontalAlignment = HorizontalAlignment.Right,
            Margin = new Thickness(0, 0, 0, 4)
        };
        panel.Children.Add(counter);

        var initial = defaultName.Length > SoftMaxLength
            ? defaultName[..SoftMaxLength]
            : defaultName;

        var borderBrush = new SolidColorBrush(NormalBorder);
        var box = new TextBox
        {
            Text = initial,
            MaxLength = SoftMaxLength,
            Background = new SolidColorBrush(Color.FromRgb(0x12, 0x16, 0x1E)),
            Foreground = new SolidColorBrush(Color.FromRgb(0xE8, 0xEB, 0xF2)),
            BorderBrush = borderBrush,
            BorderThickness = new Thickness(1),
            Padding = new Thickness(8, 6, 8, 6),
            FontSize = 13
        };
        var shake = new TranslateTransform();
        box.RenderTransform = shake;
        panel.Children.Add(box);

        var status = new TextBlock
        {
            Text = "",
            Foreground = new SolidColorBrush(ErrorTextColor),
            FontSize = 11,
            Margin = new Thickness(0, 6, 0, 0),
            TextWrapping = TextWrapping.Wrap,
            MinHeight = 16
        };
        panel.Children.Add(status);

        var overLimitNotified = false;

        void UpdateCounter()
        {
            var len = box.Text?.Length ?? 0;
            counter.Text = $"{len}/{PresetsViewModel.MaxPresetNameLength}";
            counterBrush.BeginAnimation(SolidColorBrush.ColorProperty, null);
            counterBrush.Color = len > PresetsViewModel.MaxPresetNameLength ? ErrorTextColor : CounterNormal;
        }

        void ShowError(string message)
        {
            status.Text = message;
            status.Foreground = new SolidColorBrush(ErrorTextColor);
            Shake(shake);
            FlashErrorBorder(borderBrush);
        }

        void ClearError()
        {
            status.Text = "";
        }

        bool TryAccept()
        {
            var raw = box.Text ?? "";
            if (raw.Length > PresetsViewModel.MaxPresetNameLength)
            {
                ShowError($"Не больше {PresetsViewModel.MaxPresetNameLength} символов");
                return false;
            }

            var name = PresetsViewModel.ClampPresetName(raw);
            if (string.IsNullOrWhiteSpace(name))
            {
                ShowError("Название не может быть пустым");
                return false;
            }

            ResultName = name;
            return true;
        }

        box.TextChanged += (_, _) =>
        {
            var len = box.Text?.Length ?? 0;
            UpdateCounter();

            if (len > PresetsViewModel.MaxPresetNameLength)
            {
                if (!overLimitNotified)
                {
                    overLimitNotified = true;
                    ShowError($"Не больше {PresetsViewModel.MaxPresetNameLength} символов");
                }
            }
            else
            {
                overLimitNotified = false;
                if (!string.IsNullOrEmpty(status.Text))
                    ClearError();
            }
        };

        UpdateCounter();

        var buttons = new StackPanel
        {
            Orientation = Orientation.Horizontal,
            HorizontalAlignment = HorizontalAlignment.Right,
            Margin = new Thickness(0, 14, 0, 0)
        };

        var cancel = MakeBtn("Отмена", false);
        var ok = MakeBtn("Сохранить", true);
        cancel.Click += (_, _) => { DialogResult = false; Close(); };
        ok.Click += (_, _) =>
        {
            if (!TryAccept())
                return;
            DialogResult = true;
            Close();
        };
        box.KeyDown += (_, e) =>
        {
            if (e.Key == Key.Enter)
            {
                e.Handled = true;
                if (TryAccept())
                {
                    DialogResult = true;
                    Close();
                }
            }
            else if (e.Key == Key.Escape)
            {
                e.Handled = true;
                DialogResult = false;
                Close();
            }
        };

        buttons.Children.Add(cancel);
        buttons.Children.Add(ok);
        panel.Children.Add(buttons);
        root.Child = panel;
        Content = root;

        Loaded += (_, _) =>
        {
            box.Focus();
            box.SelectAll();
        };
    }

    private static void Shake(TranslateTransform transform)
    {
        transform.BeginAnimation(TranslateTransform.XProperty, null);
        var anim = new DoubleAnimationUsingKeyFrames
        {
            Duration = TimeSpan.FromMilliseconds(420)
        };
        anim.KeyFrames.Add(new EasingDoubleKeyFrame(0, KeyTime.FromPercent(0)));
        anim.KeyFrames.Add(new EasingDoubleKeyFrame(-7, KeyTime.FromPercent(0.12)));
        anim.KeyFrames.Add(new EasingDoubleKeyFrame(7, KeyTime.FromPercent(0.28)));
        anim.KeyFrames.Add(new EasingDoubleKeyFrame(-5, KeyTime.FromPercent(0.44)));
        anim.KeyFrames.Add(new EasingDoubleKeyFrame(5, KeyTime.FromPercent(0.60)));
        anim.KeyFrames.Add(new EasingDoubleKeyFrame(-3, KeyTime.FromPercent(0.76)));
        anim.KeyFrames.Add(new EasingDoubleKeyFrame(0, KeyTime.FromPercent(1.0)));
        transform.BeginAnimation(TranslateTransform.XProperty, anim);
    }

    private static void FlashErrorBorder(SolidColorBrush brush)
    {
        brush.BeginAnimation(SolidColorBrush.ColorProperty, null);
        brush.Color = ErrorBorder;
        var fade = new ColorAnimation(ErrorBorder, NormalBorder, TimeSpan.FromMilliseconds(900))
        {
            BeginTime = TimeSpan.FromMilliseconds(250),
            EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut }
        };
        brush.BeginAnimation(SolidColorBrush.ColorProperty, fade);
    }

    private static Button MakeBtn(string text, bool accent)
    {
        var btn = new Button
        {
            Content = text,
            Margin = new Thickness(8, 0, 0, 0),
            Padding = new Thickness(12, 5, 12, 5),
            Cursor = Cursors.Hand,
            FontSize = 12
        };
        btn.Template = CreateBtnTemplate(accent);
        return btn;
    }

    private static ControlTemplate CreateBtnTemplate(bool accent)
    {
        var template = new ControlTemplate(typeof(Button));
        var border = new FrameworkElementFactory(typeof(Border));
        border.SetValue(Border.CornerRadiusProperty, new CornerRadius(6));
        border.SetValue(Border.PaddingProperty, new TemplateBindingExtension(PaddingProperty));
        border.SetValue(Border.BackgroundProperty, new SolidColorBrush(
            accent ? Color.FromRgb(0x10, 0x28, 0x30) : Color.FromRgb(0x12, 0x16, 0x1E)));
        border.SetValue(Border.BorderBrushProperty, new SolidColorBrush(
            accent ? Color.FromRgb(0x00, 0xC8, 0xFF) : Color.FromRgb(0x24, 0x2A, 0x36)));
        border.SetValue(Border.BorderThicknessProperty, new Thickness(1));
        var content = new FrameworkElementFactory(typeof(ContentPresenter));
        content.SetValue(HorizontalAlignmentProperty, HorizontalAlignment.Center);
        content.SetValue(VerticalAlignmentProperty, VerticalAlignment.Center);
        content.SetValue(TextBlock.ForegroundProperty, new SolidColorBrush(Color.FromRgb(0xE8, 0xEB, 0xF2)));
        border.AppendChild(content);
        template.VisualTree = border;
        return template;
    }
}
