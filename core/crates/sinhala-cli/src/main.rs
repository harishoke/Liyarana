//! Headless harness: feed keystrokes, print what the composition commits.
//!
//! Every mapping question can be answered here instead of in Notepad, which is
//! why this crate exists before the Windows layer does.

use std::io::{self, Read};
use std::process::ExitCode;

use sinhala_engine::{Engine, Mode, Step};

const USAGE: &str = "\
usage: sinhala-cli [--trace] [--mode <name>] [--] [text...]

  --trace        print each keystroke and the step it produced
  --mode <name>  phonetic (default), legacy-keymap, legacy-output, transcode

Reads stdin when no text is given.
";

struct Options {
    trace: bool,
    mode: Mode,
    text: String,
}

fn parse_mode(name: &str) -> Option<Mode> {
    match name {
        "phonetic" => Some(Mode::Phonetic),
        "legacy-keymap" => Some(Mode::LegacyKeymap),
        "legacy-output" => Some(Mode::LegacyOutput),
        "transcode" => Some(Mode::Transcode),
        _ => None,
    }
}

fn parse_args(args: Vec<String>) -> Result<Options, String> {
    let mut options = Options {
        trace: false,
        mode: Mode::Phonetic,
        text: String::new(),
    };
    let mut words: Vec<String> = Vec::new();
    let mut rest = args.into_iter();
    let mut literal = false;

    while let Some(arg) = rest.next() {
        if literal {
            words.push(arg);
            continue;
        }
        match arg.as_str() {
            "--" => literal = true,
            "--trace" => options.trace = true,
            "--mode" => {
                let name = rest.next().ok_or("--mode needs a value")?;
                options.mode = parse_mode(&name).ok_or_else(|| format!("unknown mode {name}"))?;
            }
            "-h" | "--help" => return Err(String::new()),
            other => words.push(other.to_string()),
        }
    }

    options.text = if words.is_empty() {
        let mut buffer = String::new();
        io::stdin()
            .read_to_string(&mut buffer)
            .map_err(|e| e.to_string())?;
        buffer.trim_end_matches(['\n', '\r']).to_string()
    } else {
        words.join(" ")
    };

    Ok(options)
}

/// Feed input through the engine and return what ends up in the document.
fn run(engine: &mut Engine, input: &str, trace: bool) -> String {
    let mut committed = String::new();
    let mut composition = String::new();

    for ch in input.chars() {
        let step = engine.feed_char(ch);
        if trace {
            eprintln!("key {:?} -> {:?}", ch, step);
        }
        match step {
            Step::Compose(text) => composition = text,
            Step::Commit(text) => {
                composition.clear();
                committed.push_str(&text);
            }
            Step::PassThrough => {
                committed.push_str(&composition);
                composition.clear();
                committed.push(ch);
            }
            Step::Consume => {}
        }
    }

    match engine.flush() {
        Step::Commit(text) => committed.push_str(&text),
        _ => committed.push_str(&composition),
    }
    committed
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let options = match parse_args(args) {
        Ok(options) => options,
        Err(message) => {
            if !message.is_empty() {
                eprintln!("{message}");
            }
            eprint!("{USAGE}");
            return ExitCode::from(2);
        }
    };

    let mut engine = Engine::new(options.mode);
    let output = run(&mut engine, &options.text, options.trace);
    println!("{output}");
    ExitCode::SUCCESS
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn words_are_committed_with_their_separators() {
        let mut engine = Engine::new(Mode::Phonetic);
        assert_eq!(run(&mut engine, "mama ", false), "මම ");
    }

    #[test]
    fn a_trailing_word_is_flushed_at_the_end() {
        let mut engine = Engine::new(Mode::Phonetic);
        assert_eq!(run(&mut engine, "kavi", false), "කවි");
    }

    #[test]
    fn digits_break_the_composition() {
        let mut engine = Engine::new(Mode::Phonetic);
        assert_eq!(run(&mut engine, "ka1", false), "ක1");
    }
}
