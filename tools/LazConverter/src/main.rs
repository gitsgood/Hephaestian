use clap::Parser;
use laz_to_text::{user_interface, command_line_interface, Cli};

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let cli = Cli::parse();
    if cli.inputs.is_empty() {
        user_interface()?;
    }
    else {
        command_line_interface(cli)?;
    }
    
    Ok(())
}
