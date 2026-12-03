use std::{collections::{HashMap, HashSet}, fs::File, io::{BufReader, BufWriter, Write}, ops::Add, path::{Path, PathBuf}, time::Instant, vec};
use native_dialog::{DialogBuilder};
use las::{Point, Reader};
use serde::{Serialize};
use rayon::prelude::*;

pub mod constants;

pub use constants::*;

use crate::PointVector::{Casted, Uncasted};

#[repr(C)] // Ensures C-compatible memory layout
#[derive(Serialize, Clone, Copy, bytemuck::Pod, bytemuck::Zeroable)]
pub struct LazPoint {
    pub x: f64,
    pub y: f64,
    pub z: f64,
    pub intensity: f64
}

impl LazPoint {
    pub fn from(input: &Point) -> Result<LazPoint, Box<dyn std::error::Error>> {
        let parsed_point = LazPoint { x: (input.x as f64), y: (input.y as f64), z: (input.z as f64), intensity: (input.intensity as f64 / u16::MAX as f64) };
        Ok(parsed_point)
    }

    pub fn new(in_x: f64, in_y: f64, in_z: f64) -> LazPoint {
        let new_point: LazPoint = LazPoint { x: (in_x), y: (in_y), z: (in_z), intensity: 0 as f64 };
        new_point
    }

    pub fn get_highest_numbers_point(&self, other_point: &LazPoint) -> LazPoint {
        let superior_point = LazPoint::new(
            self.x.max(other_point.x), 
            self.y.max(other_point.y), 
            self.z.max(other_point.z));
        superior_point
    }

    pub fn get_lowest_numbers_point(&self, other_point: &LazPoint) -> LazPoint {
        let inferior_point = LazPoint::new(
            self.x.min(other_point.x), 
            self.y.min(other_point.y), 
            self.z.min(other_point.z));
        inferior_point
    }

    pub fn add(&self, other_point: &LazPoint) -> LazPoint {
        let sum_point = LazPoint::new(
            self.x.add(other_point.x), 
            self.y.add(other_point.y), 
            self.z.add(other_point.z));
        sum_point
    }

    pub fn divide_by_number(&self, number: f64) -> LazPoint {
        let quotient_point = LazPoint::new(
            self.x / number, 
            self.y / number, 
            self.z / number);
        quotient_point
    }

    pub fn multiply_by_number(&self, number: f64) -> LazPoint {
        let product_point = LazPoint::new(
            self.x * number, 
            self.y * number, 
            self.z * number);
        product_point
    }

    pub fn get_as_f32(&self) -> LazPoint32 {
        let number_throuple = LazPoint32{x: self.x as f32, y: self.y as f32, z: self.z as f32, i: self.intensity as f32 / u16::MAX as f32};
        number_throuple
    }

    pub fn vulkan_axis_swap(&mut self) -> Result<(), Box<dyn std::error::Error>> {
        let corrected_y = self.z;
        let corrected_z = -self.y;

        self.y = corrected_y;
        self.z = corrected_z;
        Ok(())
    }
}

#[repr(C)] // Ensures C-compatible memory layout
#[derive(Serialize, Clone, Copy, bytemuck::Pod, bytemuck::Zeroable)]
pub struct LazPoint32 {
    pub x: f32,
    pub y: f32,
    pub z: f32,
    pub i: f32
}

impl LazPoint32 {
    pub fn vulkan_axis_swap(&mut self) -> Result<(), Box<dyn std::error::Error>> {
        let corrected_y = self.z;
        let corrected_z = -self.y;

        self.y = corrected_y;
        self.z = corrected_z;
        Ok(())
    }
}

#[derive(Serialize, Clone)]
#[serde(untagged)]
pub enum PointVector {
    Uncasted(Vec<LazPoint>),
    Casted(Vec<LazPoint32>),
}

impl PointVector {
    pub fn cast(&self) -> Result<Vec<LazPoint32>, Box<dyn std::error::Error>> {
        match self {
            Uncasted(s) => {
                let mut casted_points: Vec<LazPoint32> = vec![];
                casted_points.reserve(s.len());
                for point in s {
                    casted_points.push(point.get_as_f32());
                }
                Ok(casted_points)
            }
            Casted(s) => Ok(s.to_vec())
        }
    }

    pub fn cast_self(&mut self) -> Result<(), Box<dyn std::error::Error>> {
        let new_self = self.cast()?;
        *self = Casted(new_self);
        Ok(())
    }

    pub fn get(&self) -> Result<&Vec<LazPoint>, Box<dyn std::error::Error>> {
        match &self {
            Uncasted(u) => Ok(u),
            _ => return Err("Points aren't supposed to be casted at this stage...".into())
        }
    }

    pub fn get_mut(&mut self) -> Result<&mut Vec<LazPoint>, Box<dyn std::error::Error>> {
        match self {
            Uncasted(u) => Ok(u),
            _ => return Err("Points aren't supposed to be casted at this stage...".into())
        }
    }

    pub fn get_casted(&self) -> Result<&Vec<LazPoint32>, Box<dyn std::error::Error>> {
        match &self {
            Casted(u) => Ok(u),
            _ => return Err("Points aren't supposed to be uncasted at this stage...".into())
        }
    }

    pub fn get_casted_mut(&mut self) -> Result<&mut Vec<LazPoint32>, Box<dyn std::error::Error>> {
        match self {
            Casted(u) => Ok(u),
            _ => return Err("Points aren't supposed to be uncasted at this stage...".into())
        }
    }
}

#[derive(Serialize)]
pub struct LazInfo {
    pub point_count: usize,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub maximum_dimensions_point: Option<LazPoint>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub minimum_dimensions_point: Option<LazPoint>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub mean_dimensions_point: Option<LazPoint>,
    pub points: PointVector
}

impl LazInfo {
    pub fn new_with_path<P :AsRef<Path>>(path: P) -> Result<LazInfo, Box<dyn std::error::Error>> {
        let mut reader = Reader::from_path(path)?;
        let pd = reader.read_all()?;
        
        let mut point_vec:Vec<LazPoint> = Vec::with_capacity(pd.len());

        for point in pd.points() {
            let p = point?;
            if p.classification == las::point::Classification::Ground {
                point_vec.push(LazPoint::from(&p)?);
            }
        }

        let count = point_vec.len();

        let highest_point = LazPoint::new(f64::MIN, f64::MIN, f64::MIN);
        let lowest_point = LazPoint::new(f64::MAX, f64::MAX, f64::MAX);
        let mean_point = LazPoint::new(0.0, 0.0, 0.0);

        Ok(LazInfo { 
            point_count: count,
            maximum_dimensions_point: Some(highest_point),
            minimum_dimensions_point: Some(lowest_point),
            mean_dimensions_point: Some(mean_point),
            points: PointVector::Uncasted(point_vec)})
    }

    pub fn merge(&mut self, other_laz: &mut LazInfo) -> Result<(), Box<dyn std::error::Error>> {
        let count_sum = self.point_count + other_laz.point_count;
        self.point_count = count_sum;

        self.points.get_mut()?.append(other_laz.points.get_mut()?);

        Ok(())
    }

    pub fn generate_scaled_points(&mut self) -> Result<(), Box<dyn std::error::Error>> {
        // Calculating new scaling for the points...
        let range_x = self.maximum_dimensions_point.unwrap().x - self.minimum_dimensions_point.unwrap().x;
        let range_y = self.maximum_dimensions_point.unwrap().y - self.minimum_dimensions_point.unwrap().y;
        let range_z = self.maximum_dimensions_point.unwrap().z - self.minimum_dimensions_point.unwrap().z;

        let max_range = range_x.max(range_y).max(range_z);

        let scale = if max_range == 0.0 {1.0} else {max_range / 100.0};

        let scaled_point_vec = self.points.get_mut()?;

        /*
        for unscaled_point in &mut scaled_point_vec {
            unscaled_point.x = (unscaled_point.x - self.minimum_dimensions_point.x)/scale;
            unscaled_point.y = (unscaled_point.y - self.minimum_dimensions_point.y)/scale;
            unscaled_point.z = (unscaled_point.z - self.minimum_dimensions_point.z)/scale;
        }
        */
        
        // Parallelising this seems to actually increase the speed of the first merge by a few ms...
        scaled_point_vec.par_iter_mut().for_each(|unscaled_point| {
            unscaled_point.x = (unscaled_point.x - self.minimum_dimensions_point.unwrap().x) / scale;
            unscaled_point.y = (unscaled_point.y - self.minimum_dimensions_point.unwrap().y) / scale;
            unscaled_point.z = (unscaled_point.z - self.minimum_dimensions_point.unwrap().z) / scale;
        });

        self.points = Uncasted(scaled_point_vec.clone());
        self.maximum_dimensions_point = None;
        self.minimum_dimensions_point = None;
        self.mean_dimensions_point = None;

        Ok(())
    }

    pub fn generate_stat_points(&mut self) -> Result<(), Box<dyn std::error::Error>> {
        // The monstrosity below contributes in reducing the runtime of this program by about 40ms, which is incredibly significant.
        // Figured a presentation of what exactly happens is in order...
        // Rayon is a parallelisation crate (rust library) that allows one to iterate in parallel over lists such as vectors by utilising all the threads you got.
        let stats = self.points.get()?.par_iter()
            // This here first stage is the fold. Rayon will divide the workload into chunks and pass it off to each thread.
            // Each thread will then perform the operation enclosed in the "fold_op" parameter, basically finding the max, min, and total sum of every chunk.
            .fold(
            ||(
                LazPoint::new(f64::MIN, f64::MIN, f64::MIN), // highest
                LazPoint::new(f64::MAX, f64::MAX, f64::MAX), // lowest
                LazPoint::new(0.0, 0.0, 0.0),               // sum
            ),
            |mut point_throuple: (LazPoint, LazPoint, LazPoint), point_from_vector: &LazPoint|{
                point_throuple.0 = point_throuple.0.get_highest_numbers_point(point_from_vector);
                point_throuple.1 = point_throuple.1.get_lowest_numbers_point(point_from_vector);
                point_throuple.2 = point_throuple.2.add(point_from_vector);
                point_throuple
            })
            // Once each thread is done, we "reduce" the chunks by performing an operation on whatever it is they returned.
            // In this case, each thread comes back with a "throuple" (tuple containing 3 elements).
            // We then operate on them in order to find the max, min and sum of ALL the threads.
            // For thousands of points, the below would have to only compare a handful of numbers to find the wanted result.
            .reduce(
                || (
                    LazPoint::new(f64::MIN, f64::MIN, f64::MIN),
                    LazPoint::new(f64::MAX, f64::MAX, f64::MAX),
                    LazPoint::new(0.0, 0.0, 0.0),
                ), 
                |mut another_point_throuple: (LazPoint, LazPoint, LazPoint), previous_point_throuple: (LazPoint, LazPoint, LazPoint)| {
                    another_point_throuple.0 = another_point_throuple.0.get_highest_numbers_point(&previous_point_throuple.0);
                    another_point_throuple.1 = another_point_throuple.1.get_lowest_numbers_point(&previous_point_throuple.1);
                    another_point_throuple.2 = another_point_throuple.2.add(&previous_point_throuple.2);
                    another_point_throuple
                },
            );
        let (highest_point, lowest_point, total_sum) = stats;

        let count_for_division = self.point_count as f64;
        let mean_point = total_sum.divide_by_number(count_for_division);

        self.maximum_dimensions_point = Some(highest_point);
        self.minimum_dimensions_point = Some(lowest_point);
        self.mean_dimensions_point = Some(mean_point);

        Ok(())
    }

    pub fn default() -> LazInfo {
        let default = LazInfo{
            point_count: 0,
            maximum_dimensions_point: Some(LazPoint { x: f64::MIN, y: f64::MIN, z: f64::MIN, intensity: 0.0 }),
            minimum_dimensions_point: Some(LazPoint { x: f64::MAX, y: f64::MAX, z: f64::MAX, intensity: 0.0 }),
            mean_dimensions_point: Some(LazPoint { x: 0.0, y: 0.0, z: 0.0, intensity: 0.0 }),
            points: Uncasted(vec![])
        };
        default
    }

    pub fn print_as_text<P: AsRef<Path>>(&self, path: P) -> Result<(), Box<dyn std::error::Error>> {
        let file = File::create(path)?;
        let mut writer = BufWriter::new(file);

        writeln!(writer, "{}" ,&self.point_count)?;

        //let points_to_write = self.points.cast()?;

        match self.points {
            Casted(ref points_to_write) => {
                for point in points_to_write {
                    writeln!(writer, "{:.2}\t{:.2}\t{:.2}\t{:.2}", point.x, point.y, point.z, point.i)?;
                }
            }
            Uncasted(ref points_to_write) => {
                for point in points_to_write {
                    writeln!(writer, "{:.2}\t{:.2}\t{:.2}\t{:.2}", point.x, point.y, point.z, point.intensity)?;
                }
            }
        }

        writer.flush()?;

        Ok(())
    }

    pub fn print_as_json<P: AsRef<Path>>(&self, path: P) -> Result<(), Box<dyn std::error::Error>> {
        //self.points.cast_self()?;
        write_json(&self, path)?;

        Ok(())
    }

    pub fn print_as_binary<P :AsRef<Path>>(&self, path: P) -> Result<(), Box<dyn std::error::Error>> {
        //let point_vec = self.points.cast()?;

        let file = File::create(path)?;
        let mut writer = BufWriter::new(file);

        match self.points {
            Casted(ref p) => {
                for f32_chunk in p.chunks(10000) {
                //let mut f32_chunk: Vec<LazPoint32> = chunk.iter().map(|point|point.get_as_f32()).collect();
                //f32_chunk.iter_mut().for_each(|point|point.vulkan_axis_swap().unwrap());

                let bytes: &[u8] = bytemuck::cast_slice(&f32_chunk);
                writer.write_all(bytes)?;
                }
            }
            Uncasted(ref p) => {
                for f64_chunk in p.chunks(10000) {
                //let mut f32_chunk: Vec<LazPoint32> = chunk.iter().map(|point|point.get_as_f32()).collect();
                //f32_chunk.iter_mut().for_each(|point|point.vulkan_axis_swap().unwrap());

                let bytes: &[u8] = bytemuck::cast_slice(&f64_chunk);
                writer.write_all(bytes)?;
                }
            }
        }

        writer.flush()?;
        Ok(())
    }
}

pub fn process_laz_list(list: Vec<LazInfo>) -> Result<LazInfo, Box<dyn std::error::Error>> {
    let final_laz_info = list.into_par_iter().reduce(
        || LazInfo::default(), 
        |mut laz_a, mut laz_b|{
            laz_a.merge(&mut laz_b).unwrap();
            laz_a
        }
    );

    Ok(final_laz_info)
}

pub fn get_file_list<P :AsRef<Path>>(path: P) -> Result<Vec<PathBuf>, Box<dyn std::error::Error>> {
    let files_list: Vec<PathBuf> = walkdir::WalkDir::new(path)
        .into_iter()
        .filter_map(Result::ok)
        .filter(|entry| {
            entry.path().extension().and_then(|extension| extension.to_str()) == Some("laz")
        })
        .map(|entry| entry.into_path())
        .collect();

    Ok(files_list)
}

fn compute_hash<P :AsRef<Path>>(path: P) -> Result<blake3::Hash, Box<dyn std::error::Error>> {
    let file = File::open(path)?;
    let mut reader = BufReader::new(file);
    let mut hasher = blake3::Hasher::new();
    
    let mut buffer = [0; 8192]; 
    loop {
        let bytes_read = std::io::Read::read(&mut reader, &mut buffer)?;
        if bytes_read == 0 { break; }
        hasher.update(&buffer[..bytes_read]);
    }
    
    Ok(hasher.finalize())
}

pub fn get_unique_file_list(file_list: Vec<PathBuf>) -> Result<Vec<PathBuf>, Box<dyn std::error::Error>> {
    // Key: file size (u64), Value: list of paths with that size
    let mut size_groups: HashMap<u64, Vec<PathBuf>> = HashMap::new();

    for entry in file_list {
        let metadata = entry.metadata()?;
        let size = metadata.len();
        size_groups.entry(size).or_default().push(entry);
    }

    let mut final_list = Vec::new();
    let mut seen_hashes = HashSet::new();

    for (_size, paths) in size_groups {
        if paths.len() == 1 {
            // Only one file has this size, it must be unique
            final_list.push(paths[0].clone());
        } else {
            // Multiple files have the same size, we hash them to quickly find out what they're made of
            for path in paths {
                let hash = compute_hash(&path)?;
                // insert returns true if the value was not already present
                if seen_hashes.insert(hash) {
                    final_list.push(path);
                } else {
                    println!("Skipping duplicate file: {:?}", path.file_name().unwrap());
                }
            }
        }
    }

    Ok(final_list)
}

pub fn get_laz_files() -> Result<Vec<PathBuf>, Box<dyn std::error::Error>> {
    let path = DialogBuilder::file()
    //.set_location(&std::env::current_dir().unwrap())
    .set_title("Which LAZ files do you want to convert?")
    .set_location("~/")
    .add_filter("LAZ", ["laz"])
    .open_multiple_file()
    .show()?;

    Ok(path)
}

pub fn get_laz_file() -> Option<PathBuf> {
    let path = DialogBuilder::file()
    //.set_location(&std::env::current_dir().unwrap())
    .set_title("Which LAZ file do you want to convert?")
    .set_location("~/")
    .add_filter("LAZ", ["laz"])
    .open_single_file()
    .show()
    .unwrap()?;

    Some(path)
}

pub fn get_folder(message: &str, suffix_to_append: Option<&str>) -> Result<PathBuf, Box<dyn std::error::Error>> {
    let path = DialogBuilder::file()
    .set_title(message)
    .open_single_dir()
    .show()?
    .unwrap();

    if suffix_to_append.is_none(){
        Ok(path)
    }
    else {
        let output_path = match path.into_os_string().into_string() {
            Ok(string) => string.add(suffix_to_append.unwrap()),
            Err(os_string) => { 
                return Err(format!("User's output path contained invalid UTF-8: {:?}", os_string).into());
            }
        };
        Ok(PathBuf::from(output_path))
    }
}

pub fn write_json<S: Serialize, P: AsRef<Path>>(target: &S, path: P) -> Result<(), Box<dyn std::error::Error>> {
    let file = std::fs::File::create(path.as_ref())?;

    let writer = BufWriter::new(file);
    serde_json::to_writer(writer, target)?;

    //serde_json::to_writer_pretty(file, target)?;
    Ok(())
}

pub fn time_it<F, R>(name: &str, f: F) -> R 
where 
    F: FnOnce() -> R 
{
    let start = Instant::now();
    let result = f();
    let duration = start.elapsed();
    println!("{}: took {:?}", name, duration);
    result
}

pub fn user_querry(querry_msg: &str) -> Result<u8, Box<dyn std::error::Error>> {
    println!("{}", querry_msg);

    let mut users_input = String::new();
    std::io::stdin().read_line(&mut users_input)?;

    let users_will: u8 = match users_input.trim().parse() {
        Ok(num) => num,
        Err(_) => u8::MAX
    };
    Ok(users_will)
}

pub fn user_interface() -> Result<(), Box<dyn std::error::Error>> {
    let mut lazes_info : Vec<LazInfo> = vec![];
    let mut selected_files_list : Vec<PathBuf> = vec![];
    let mut unique_files_list : Vec<PathBuf> = vec![];

    loop 
    {
        match user_querry("------------------------------\nDo you wish to process a single LAZ, or multiple ones?\n1: Just one\n2: A few (same folder)\nElse: ALL of them (recusive folder search)")? {
            1 => {selected_files_list.push(get_laz_file().unwrap());}
            2 => {selected_files_list.append(&mut get_laz_files()?);}
            _ => {selected_files_list.append(&mut get_file_list(get_folder("Select the folder you wish to recursively scour for LAZ files?", None).unwrap())?);}
        }

        match user_querry("Did you get all the files you wanted?\n1: Yes\nElse: No, I want more")? {
            1 => {println!("Proceeding...");break}
            _ => {println!("Repeating selection...")}
        }
    }

    time_it("Filtering out duplicate files...", ||{unique_files_list = get_unique_file_list(selected_files_list).expect("Couldn't filter the duplicates...")});

    //time_it("Processing all the LAZ files...", || {unique_files_list.iter().for_each(|laz_path| lazes_info.push(LazInfo::new_with_path(laz_path.to_owned()).unwrap()))});
    time_it("Processing all the LAZ files...", || {
        let results: Vec<LazInfo> = unique_files_list.par_iter().map(|laz_path| {LazInfo::new_with_path(laz_path).expect("Couldn't read the laz")}).collect();
        lazes_info.extend(results);
    });

    let mut laz_info = time_it("Merging the LAZ data into a coherent whole...", || { process_laz_list(lazes_info)})?;

    // Calculating statistical points ONCE
    time_it("Calculating statistical points...", || {laz_info.generate_stat_points()})?;
    
    match user_querry("------------------------------\nDo you wish to scale and translate the points such that the volume they occupy is smaller (they are closer together) and they begin at x = 0 and z = 0 in your renderer?\n1: Yes\nElse: No thanks, I got that covered my own way")? {
        1 => {time_it("Translating and scaling points...", || {laz_info.generate_scaled_points()})?;}
        _ => {println!("Keeping the points as is.\nIf you print the data as json, it will include the fields:\n-'maximum_dimensions_point'\n-'minimum_dimensions_point'\n-'mean_dimensions_point'\nThey ought to help with your calculations ;)\nProceeding...")}
    }

    //time_it("Casting to f32 for glm::vec3 compat", || {laz_info.points.cast_self()})?;

    //time_it("Performing axis swap for correct vulkan rendering...", || {laz_info.points.get_casted_mut().unwrap().iter_mut().for_each(|point|point.vulkan_axis_swap().unwrap())});

    loop 
    {
        match user_querry("------------------------------\nWhat file extension do you wish your data to have?\n1: json\n2: binary\nElse: txt")? {
            1 => {
                println!("You selected json...");
                let output_path = get_folder("Where do you want your LAZ json file placed?", Some(JSON_NAME))?;
                time_it("Printing the json", || {
                    laz_info.print_as_json(output_path).expect("Couldn't print the json");
                });
            }
            2 => {
                println!("You selected binary...");
                let output_path = get_folder("Where do you want your LAZ binary file placed?", Some(BINARY_NAME))?;
                time_it("Printing the binary", || {
                    laz_info.print_as_binary(output_path).expect("Couldn't print the binary");
                });
            }
            _ => {
                println!("You selected txt...");
                let output_path = get_folder("Where do you want your LAZ txt file placed?", Some(TXT_NAME))?;
                time_it("Printing the txt", || {
                    laz_info.print_as_text(output_path).expect("Couldn't print the txt");
                });
            }
        }

        match user_querry("Do you want to print this in another format?\n1: Yes\nElse: No im good")? {
            1 => {println!("Repeating printing selection process...")}
            _ => {println!("Shutting down...");break}
        }
    }

    Ok(())
}

// CLI setup

use clap::{Parser, ValueEnum};

#[derive(Clone, Copy, ValueEnum)]
pub enum Format { Json, Binary, Txt }

#[derive(Parser)]
#[command(version, about = "Convert LAZ point clouds to json / binary / txt")]
pub struct Cli {
    /// LAZ files and/or folders (folders are searched recursively)
    pub inputs: Vec<PathBuf>,

    /// Output format, can be repeated: -f json -f binary
    #[arg(short, long, value_enum)]
    pub format: Vec<Format>,

    /// Folder to write the output files into
    #[arg(short, long, default_value = ".")]
    pub output: PathBuf,

    /// Scale and translate the points so they start at x = 0, z = 0
    #[arg(short, long)]
    pub scale: bool,

    /// Swaps Y axis with Z, and Z with -Y. Makes it vulkan compatible
    #[arg(short, long)]
    pub axis_swap: bool,
}

pub fn command_line_interface(cli: Cli) -> Result<(), Box<dyn std::error::Error>> {
    let mut files = Vec::new();
    for input in &cli.inputs {
        if input.is_dir() { files.append(&mut get_file_list(input)?); }
        else { files.push(input.clone()); }
    }
    let files = get_unique_file_list(files)?;

    let lazes: Vec<LazInfo> = files.par_iter()
        .map(|p| LazInfo::new_with_path(p).expect("Couldn't read the laz"))
        .collect();
    let mut laz_info = process_laz_list(lazes)?;

    laz_info.generate_stat_points()?;
    if cli.scale { laz_info.generate_scaled_points()?; }
    //laz_info.points.cast_self()?;
    if cli.axis_swap { laz_info.points.get_mut()?.iter_mut().for_each(|p| p.vulkan_axis_swap().unwrap()) };

    let formats = if cli.format.is_empty() { vec![Format::Txt] } else { cli.format };
    for format in formats {
        match format {
            Format::Json   => laz_info.print_as_json(cli.output.join(JSON_NAME.trim_start_matches('/')))?,
            Format::Binary => laz_info.print_as_binary(cli.output.join(BINARY_NAME.trim_start_matches('/')))?,
            Format::Txt    => laz_info.print_as_text(cli.output.join(TXT_NAME.trim_start_matches('/')))?,
        }
    }

    Ok(())
}