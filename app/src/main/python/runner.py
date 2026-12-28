import io
import os
import sys
import traceback


def pyver():
    return sys.version.split()[0]


def run_code(code, cwd=None):
    """把用户代码跑一遍，把 print 输出和异常都抓成一段文本回去。"""
    old_out, old_err = sys.stdout, sys.stderr
    old_input = __builtins__.get("input") if isinstance(__builtins__, dict) else getattr(__builtins__, "input", None)
    buf = io.StringIO()
    sys.stdout = buf
    sys.stderr = buf
    note = ""

    def fake_input(prompt=""):
        raise RuntimeError("手机版不支持 input()（没有键盘输入通道），请把值直接写在代码里")

    try:
        import builtins
        builtins.input = fake_input
    except Exception:
        pass

    old_cwd = None
    try:
        if cwd:
            old_cwd = os.getcwd()
            os.chdir(cwd)
        g = {"__name__": "__main__", "__file__": os.path.join(cwd or ".", "main.py")}
        exec(compile(code, "<editor>", "exec"), g)
    except SystemExit:
        pass
    except BaseException as e:
        # 把 run_code 自己那一层栈帧砍掉，报错里只留用户代码的行号，别让人以为错在编辑器里
        tb = e.__traceback__
        if tb is not None:
            tb = tb.tb_next
        note = "".join(traceback.format_exception(type(e), e, tb))
    finally:
        sys.stdout, sys.stderr = old_out, old_err
        try:
            import builtins
            if old_input is not None:
                builtins.input = old_input
        except Exception:
            pass
        if old_cwd:
            try:
                os.chdir(old_cwd)
            except Exception:
                pass

    text = buf.getvalue()
    if note:
        text = (text + "\n" if text else "") + note
    if not text:
        text = "[运行结束，没有输出]"
    return text