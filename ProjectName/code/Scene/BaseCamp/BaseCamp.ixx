export module Scene.BaseCamp;
import Scene.SceneBase;
import UI.UIManager;
import <string>;
import <vector>;

export namespace scene
{
    /// <summary>遠征外の固定画面。戦闘オブジェクトを生成・更新しない。</summary>
    class BaseCamp final : public SceneBase
    {
    public:
        /// <summary>野営地の画像を独立した読み込み区間で取得する。</summary>
        /// <returns>失敗時にタイトルへ戻る置換要求。</returns>
        static CmdReplace Start();
        /// <summary>配置・基礎値を読み、入力対象を作成する。</summary>
        BaseCamp();
        /// <summary>この画面のレイヤー登録だけを解除する。</summary>
        ~BaseCamp() override;
        /// <summary>登録済みの全画像の寸法を確認する。</summary>
        void Init() override;
        /// <summary>表示座標を内部座標に変換して操作要求を処理する。</summary>
        /// <returns>依頼選択、タイトル、または継続。</returns>
        SceneCmd Update() override;
        /// <summary>レイヤー、案内、情報パネルの順に描画する。</summary>
        void Draw() override;
    private:
        enum class Action { None, Caravan, Map, Guard, Back, Close };
        struct Target
        {
            ui::UIElementID id;
            std::string label;
            int x, y;
        };
        std::vector<std::string> m_layers;
        std::vector<Target> m_targets;
        std::vector<std::string> m_health;
        std::string m_attack;
        ui::UIManager m_ui;
        ui::UIElementID m_close{};
        Action m_request = Action::None;
        Action m_panel = Action::None;
        bool m_invalid = false;
    };
}
